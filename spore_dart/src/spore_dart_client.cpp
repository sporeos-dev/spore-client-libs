// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "spore_dart_wrapper.h"
#include "spore_c.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

struct spore_dart_client
{
    std::unique_ptr<spore_client_t, decltype(&spore_client_destroy)> core{ nullptr, spore_client_destroy };
    using Writer = std::unique_ptr<spore_stream_t, decltype(&spore_stream_destroy)>;
    // Dart serializes outbound operations, including writer creation and disposal.
    std::map<uint64_t, Writer> writers;
    uint64_t nextWriter = 1;
    spore_dart_event_fn emit = nullptr;
    std::thread worker;
    std::mutex stateMu;
    std::condition_variable readyCv;
    bool connected = false;
    bool ready = false;
    bool stopping = false;
};

namespace
{
    std::mutex clientsMu;
    std::map<spore_client_t*, spore_dart_client*> clients;

    spore_dart_client& lookup(spore_client_t* core)
    {
        std::lock_guard<std::mutex> guard(clientsMu);
        return *clients.at(core);
    }

    char* copyText(std::string_view text)
    {
        auto* result = static_cast<char*>(std::malloc(text.size() + 1));
        if (!result)
            std::abort();
        if (!text.empty())
            std::memcpy(result, text.data(), text.size());
        result[text.size()] = '\0';
        return result;
    }

    void emitText(spore_dart_client& client, spore_dart_event_kind kind, std::string_view text)
    {
        client.emit(kind, copyText(text), text.size());
    }

    template<spore_dart_event_kind Kind, typename T, const char* (*Raw)(const T*, size_t*)>
    void onMessage(spore_client_t* core, const T* message)
    {
        size_t size = 0;
        const char* data = Raw(message, &size);
        emitText(lookup(core), Kind, data ? std::string_view(data, size) : std::string_view{});
    }

    template<spore_dart_event_kind Kind>
    void onStream(spore_client_t* core, const spore_stream_t* stream)
    {
        const char* raw = spore_stream_get_raw(stream);
        const char* field = spore_stream_get_field(stream);
        emitText(lookup(core), Kind, std::string(field ? field : "") + '\n' + (raw ? raw : ""));
    }

    void onResponse(spore_client_t* core, const spore_response_t* response,
                    const spore_response_error_t* error)
    {
        if (error)
            onMessage<SPORE_DART_REJECTION, spore_response_error_t, spore_response_error_get_raw>(core, error);
        else
            onMessage<SPORE_DART_RESPONSE, spore_response_t, spore_response_get_raw>(core, response);
    }

    void onParseError(spore_client_t* core, const char* code, const char* what, const char* raw)
    {
        emitText(lookup(core), SPORE_DART_PARSE_ERROR,
                 std::string(code ? code : "") + '\n' + (what ? what : "") + '\n' + (raw ? raw : ""));
    }

    bool onSetup(spore_client_t* core)
    {
        auto& client = lookup(core);
        std::unique_lock<std::mutex> lock(client.stateMu);
        if (client.stopping)
            return false;
        client.emit(SPORE_DART_SETUP, nullptr, 0);
        // The shared listener joins this callback after EOF. Notice EOF even
        // when Dart is still waiting on an asynchronous setup operation.
        while (!client.ready && !client.stopping && spore_client_is_connected(core))
            client.readyCv.wait_for(lock, std::chrono::milliseconds(50));
        return client.ready && !client.stopping && spore_client_is_connected(core);
    }

    void registerHandlers(spore_client_t* core)
    {
        spore_client_set_ready_handler(core, onSetup);
        spore_client_register_request_handler(core, onMessage<SPORE_DART_REQUEST, spore_request_t, spore_request_get_raw>);
        spore_client_register_guard_handler(core, onMessage<SPORE_DART_GUARD, spore_request_t, spore_request_get_raw>);
        spore_client_register_mutate_handler(core, onMessage<SPORE_DART_MUTATE, spore_request_t, spore_request_get_raw>);
        spore_client_register_response_handler(core, onResponse);
        spore_client_register_publish_handler(core, onMessage<SPORE_DART_PUBLISH, spore_publish_t, spore_publish_get_raw>);
        spore_client_register_witness_handler(core, onMessage<SPORE_DART_WITNESS, spore_witness_t, spore_witness_get_raw>);
        spore_client_register_watch_attach_handler(core, onMessage<SPORE_DART_WATCH_ATTACH, spore_watch_t, spore_watch_get_raw>);
        spore_client_register_watch_detach_handler(core, onMessage<SPORE_DART_WATCH_DETACH, spore_watch_t, spore_watch_get_raw>);
        spore_client_register_watch_emit_handler(core, onMessage<SPORE_DART_WATCH_EMIT, spore_watch_t, spore_watch_get_raw>);
        spore_client_register_watch_end_handler(core, onMessage<SPORE_DART_WATCH_END, spore_watch_t, spore_watch_get_raw>);
        spore_client_register_stream_open_handler(core, onStream<SPORE_DART_STREAM_OPEN>);
        spore_client_register_stream_handler(core, onStream<SPORE_DART_STREAM_CHUNK>);
        spore_client_register_stream_close_handler(core, onStream<SPORE_DART_STREAM_CLOSE>);
        spore_client_register_parse_error_handler(core, onParseError);
    }

    std::string lastError(spore_client_t* core)
    {
        const char* code = spore_client_get_error_code(core);
        const char* what = spore_client_get_error_what(core);
        return std::string(code ? code : "ClientError") + ": " + (what ? what : "Spore operation failed");
    }

    char* streamResult(spore_stream_result_t result)
    {
        switch (result)
        {
            case SPORE_STREAM_OK:
                return nullptr;
            case SPORE_STREAM_NOT_CONNECTED:
                return copyText("NotConnected: client is not connected");
            case SPORE_STREAM_INVALID_ARGUMENT:
                return copyText("InvalidArgument: invalid stream frame");
            case SPORE_STREAM_INVALID_STATE:
                return copyText("InvalidState: stream operation is not allowed");
            case SPORE_STREAM_CLOSED:
                return copyText("Closed: stream is closed");
            default:
                return copyText("SendFailed: failed to write to socket");
        }
    }

    spore_string_view_t textView(const char* text)
    {
        return { text, text ? std::strlen(text) : 0 };
    }
}

spore_dart_client* spore_dart_client_start(const char* node_id, const char* socket_path,
                                          spore_dart_event_fn emit)
{
    try
    {
        auto client = std::make_unique<spore_dart_client>();
        client->core.reset(spore_client_create(node_id));
        if (!client->core || !emit)
            return nullptr;
        client->emit = emit;
        auto* core = client->core.get();
        registerHandlers(core);
        std::string path = socket_path ? socket_path : "";
        std::lock_guard<std::mutex> guard(clientsMu);
        clients.emplace(core, client.get());
        try
        {
            client->worker = std::thread([session = client.get(), path = std::move(path)] {
                auto* core = session->core.get();
                spore_client_connect_at(core, path.empty() ? nullptr : path.c_str());
                if (spore_client_is_connected(core))
                {
                    bool listen;
                    {
                        std::lock_guard<std::mutex> lock(session->stateMu);
                        session->connected = true;
                        listen = !session->stopping;
                    }
                    if (listen)
                        spore_client_listen(core);
                    else
                        spore_client_disconnect(core);
                }
                else
                    emitText(*session, SPORE_DART_FAILURE, lastError(core));
                {
                    std::lock_guard<std::mutex> lock(session->stateMu);
                    session->connected = false;
                }
                session->emit(SPORE_DART_CLOSED, nullptr, 0);
            });
        }
        catch (const std::system_error&)
        {
            clients.erase(core);
            return nullptr;
        }
        return client.release();
    }
    catch (const std::bad_alloc&)
    {
        return nullptr;
    }
}

void spore_dart_client_ready(spore_dart_client* client)
{
    std::lock_guard<std::mutex> lock(client->stateMu);
    client->ready = true;
    client->readyCv.notify_all();
}

void spore_dart_client_stop(spore_dart_client* client)
{
    std::lock_guard<std::mutex> lock(client->stateMu);
    client->stopping = true;
    if (client->connected)
        spore_client_disconnect(client->core.get());
    client->readyCv.notify_all();
}

void spore_dart_client_destroy(spore_dart_client* client)
{
    client->worker.join();
    {
        std::lock_guard<std::mutex> guard(clientsMu);
        clients.erase(client->core.get());
    }
    delete client;
}

char* spore_dart_client_send(spore_dart_client* client, const char* data, size_t size)
{
    return streamResult(spore_client_send_raw_checked(client->core.get(), data, size));
}

char* spore_dart_writer_open(spore_dart_client* client, const char* name, const char* handle,
                             const char* const* fields, size_t field_count,
                             const char* const* keys, const char* const* values, size_t arg_count,
                             const char* const* flags, size_t flag_count, uint64_t* writer)
{
    try
    {
        std::vector<spore_stream_option_t> options;
        for (size_t i = 0; i < field_count; ++i)
            options.push_back({ SPORE_STREAM_OPTION_FIELD, textView(fields[i]), {} });
        for (size_t i = 0; i < arg_count; ++i)
            options.push_back({ SPORE_STREAM_OPTION_ARG, textView(keys[i]), textView(values[i]) });
        for (size_t i = 0; i < flag_count; ++i)
            options.push_back({ SPORE_STREAM_OPTION_FLAG, textView(flags[i]), {} });
        const uint64_t id = client->nextWriter++;
        auto entry = client->writers.emplace(id, spore_dart_client::Writer(nullptr, spore_stream_destroy)).first;
        spore_stream_t* stream = nullptr;
        const auto result = spore_stream_open_with_options(client->core.get(), textView(handle), textView(name),
                                                            options.data(), options.size(), &stream);
        if (result != SPORE_STREAM_OK)
        {
            client->writers.erase(entry);
            return streamResult(result);
        }
        entry->second.reset(stream);
        *writer = id;
        return nullptr;
    }
    catch (const std::bad_alloc&)
    {
        return copyText("OutOfMemory: could not create stream writer");
    }
}

char* spore_dart_writer_update(spore_dart_client* client, uint64_t writer, uint32_t operation,
                               const char* field, const char* text, const char* code)
{
    const auto entry = client->writers.find(writer);
    if (entry == client->writers.end())
        return streamResult(SPORE_STREAM_CLOSED);
    auto* stream = entry->second.get();
    auto result = SPORE_STREAM_INVALID_ARGUMENT;
    switch (operation)
    {
        case SPORE_DART_STREAM_WRITE_CHUNK:
            result = spore_stream_chunk(stream, textView(field), textView(text));
            break;
        case SPORE_DART_STREAM_WRITE_CLOSE:
            result = spore_stream_close(stream, textView(field));
            break;
        case SPORE_DART_STREAM_WRITE_COMPLETE:
            result = spore_stream_complete(stream);
            break;
        case SPORE_DART_STREAM_WRITE_FAIL:
            result = spore_stream_fail(stream, textView(code), textView(text));
            break;
        case SPORE_DART_STREAM_WRITE_ABANDON:
            result = SPORE_STREAM_OK;
            break;
    }
    if (result == SPORE_STREAM_OK && operation >= SPORE_DART_STREAM_WRITE_COMPLETE)
        client->writers.erase(entry);
    return streamResult(result);
}
