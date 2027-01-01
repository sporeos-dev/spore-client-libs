// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "spore_c.h"
#include "defs.h"
#include "parsed_message_util.h"
#include "spore_parser.h"
#include <iostream>

// Helper: return c_str() or nullptr when the string_view is empty.
static const char* sv(std::string_view s)
{
    return s.empty() ? nullptr : s.data();
}

static void parseRaw(spore_parser_t* parser, const char* raw, size_t size, spore_message_t* message)
{
    std::string input;
    input.reserve(size);
    for (size_t i = 0; i < size; ++i)
    {
        if (raw[i] == '\r' && i + 1 < size && raw[i + 1] == '\n')
            continue;
        input += raw[i];
    }
    if (!input.empty() && input.back() == '\n')
        input.pop_back();
    spore_parse(parser, input.data(), input.size(), message);
}

static size_t copyArgIds(const spore::Message& msg, const char** out, size_t capacity)
{
    const auto& args = msg.getArgsMap();
    size_t i = 0;
    for (const auto& arg : args)
    {
        if (out && i < capacity)
            out[i] = arg.first.c_str();
        ++i;
    }
    return args.size();
}

static size_t copyFlags(const spore::Message& msg, const char** out, size_t capacity)
{
    const auto& flags = msg.getFlagsSet();
    size_t i = 0;
    for (const auto& flag : flags)
    {
        if (out && i < capacity)
            out[i] = flag.c_str();
        ++i;
    }
    return flags.size();
}

#define SPORE_MESSAGE_ACCESSORS(name, type, member)                                      \
    size_t spore_##name##_get_arg_ids(const type* h, const char** out, size_t capacity)  \
    {                                                                                    \
        return h ? copyArgIds(h->member, out, capacity) : 0;                              \
    }                                                                                    \
    size_t spore_##name##_get_flags(const type* h, const char** out, size_t capacity)    \
    {                                                                                    \
        return h ? copyFlags(h->member, out, capacity) : 0;                               \
    }                                                                                    \
    const char* spore_##name##_get_raw(const type* h, size_t* size)                      \
    {                                                                                    \
        const auto raw = h ? h->member.getRaw() : std::string_view{};                     \
        if (size) *size = raw.size();                                                     \
        return raw.data();                                                               \
    }

SPORE_MESSAGE_ACCESSORS(request, spore_request_t, request)
SPORE_MESSAGE_ACCESSORS(response, spore_response_t, response)
SPORE_MESSAGE_ACCESSORS(response_error, spore_response_error_t, error)
SPORE_MESSAGE_ACCESSORS(witness, spore_witness_t, witness)
SPORE_MESSAGE_ACCESSORS(publish, spore_publish_t, publish)
SPORE_MESSAGE_ACCESSORS(watch, spore_watch_t, watch)

#undef SPORE_MESSAGE_ACCESSORS

// ============================================================
// client
// ============================================================

spore_client_t* spore_client_create(const char* pNodeId)
{
    if (!pNodeId)
        return nullptr;
    auto* h = new spore_client_t{ spore::Client(pNodeId) };
    h->client.self = h;
    return h;
}

void spore_client_destroy(spore_client_t* hClient)
{
    delete hClient;
}

void spore_client_connect(spore_client_t* hClient)
{
    spore_client_connect_at(hClient, nullptr);
}

void spore_client_connect_at(spore_client_t* hClient, const char* pSocketPath)
{
    if (hClient)
        hClient->client.connect(pSocketPath);
}

void spore_client_disconnect(spore_client_t* hClient)
{
    if (!hClient)
        return;
    hClient->client.disconnect();
}

bool spore_client_is_connected(spore_client_t* hClient)
{
    return hClient && hClient->client.isConnected();
}

bool spore_client_has_error(spore_client_t* hClient)
{
    return hClient && hClient->client.hasError();
}

const char* spore_client_get_error_code(spore_client_t* hClient)
{
    if (!hClient || !hClient->client.hasError())
        return nullptr;
    return sv(hClient->client.getErrorCode());
}

const char* spore_client_get_error_what(spore_client_t* hClient)
{
    if (!hClient || !hClient->client.hasError())
        return nullptr;
    return sv(hClient->client.getErrorWhat());
}

// --- Handlers ---

spore_handler_t* spore_client_register_request_handler(spore_client_t* hClient, spore_request_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerRequestHandler(fn);
}

spore_handler_t* spore_client_register_guard_handler(spore_client_t* hClient, spore_request_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerGuardHandler(fn);
}

spore_handler_t* spore_client_register_mutate_handler(spore_client_t* hClient, spore_request_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerMutateHandler(fn);
}

spore_handler_t* spore_client_register_response_handler(spore_client_t* hClient,
                                                        spore_response_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerResponseHandler(fn);
}

spore_handler_t* spore_client_register_stream_handler(spore_client_t* hClient, spore_stream_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerStreamHandler(fn);
}

spore_handler_t* spore_client_register_stream_open_handler(spore_client_t* hClient, spore_stream_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerStreamOpenHandler(fn);
}

spore_handler_t* spore_client_register_stream_close_handler(spore_client_t* hClient, spore_stream_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerStreamCloseHandler(fn);
}

spore_handler_t* spore_client_register_watch_attach_handler(spore_client_t* hClient, spore_watch_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerWatchHandler(SPORE_WATCH_ATTACH, fn);
}

spore_handler_t* spore_client_register_watch_detach_handler(spore_client_t* hClient, spore_watch_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerWatchHandler(SPORE_WATCH_DETACH, fn);
}

spore_handler_t* spore_client_register_watch_emit_handler(spore_client_t* hClient, spore_watch_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerWatchHandler(SPORE_WATCH_EMIT, fn);
}

spore_handler_t* spore_client_register_watch_end_handler(spore_client_t* hClient, spore_watch_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerWatchHandler(SPORE_WATCH_END, fn);
}

const char* spore_stream_get_handle(const spore_stream_t* hStream)
{
    return hStream ? hStream->stream.getHandle().data() : nullptr;
}

const char* spore_stream_get_command(const spore_stream_t* hStream)
{
    return hStream ? hStream->stream.getCommand().data() : nullptr;
}

const char* spore_stream_get_field(const spore_stream_t* hStream)
{
    return hStream ? hStream->stream.getField().data() : nullptr;
}

const char* spore_stream_get_text(const spore_stream_t* hStream, size_t* size)
{
    const auto text = hStream ? hStream->stream.getText() : std::string_view{};
    if (size)
        *size = text.size();
    return hStream ? text.data() : nullptr;
}

const char* spore_stream_get_raw(const spore_stream_t* hStream)
{
    return hStream ? hStream->stream.getRaw().data() : nullptr;
}

spore_handler_t* spore_client_register_witness_handler(spore_client_t* hClient, spore_witness_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerWitnessHandler(fn);
}

spore_handler_t* spore_client_register_publish_handler(spore_client_t* hClient, spore_publish_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerPublishHandler(fn);
}

spore_handler_t* spore_client_register_parse_error_handler(spore_client_t* hClient,
                                                           spore_parse_error_fn fn)
{
    if (!hClient || !fn)
        return nullptr;
    return hClient->client.registerParseErrorHandler(fn);
}

void spore_client_unregister_handler(spore_client_t* hClient, spore_handler_t* hHandler)
{
    if (!hClient)
        return;
    hClient->client.unregisterHandler(hHandler);
}

void spore_client_set_ready_handler(spore_client_t* hClient, spore_ready_fn fn)
{
    if (!hClient)
        return;
    hClient->client.setReadyHandler(fn);
}

void spore_client_listen(spore_client_t* hClient)
{
    if (!hClient)
        return;
    hClient->client.listen();
}

bool spore_client_send_and_wait(spore_client_t* hClient,
                                const spore_request_t* hRequest,
                                int timeoutMs)
{
    if (!hClient || !hRequest)
        return false;
    return hClient->client.sendAndWait(hRequest, timeoutMs);
}

void spore_client_send_raw(spore_client_t* hClient, const char* pData, size_t sz)
{
    if (!hClient || !pData)
        return;
    hClient->client.sendRaw(pData, sz);
}

spore_stream_result_t spore_client_send_raw_checked(spore_client_t* hClient,
                                                    const char* pData, size_t sz)
{
    if (!hClient || !pData)
        return SPORE_STREAM_INVALID_ARGUMENT;
    return hClient->client.sendRawChecked(pData, sz);
}

// ============================================================
// request
// ============================================================

spore_request_t* spore_request_create()
{
    return new spore_request_t{};
}

spore_request_t* spore_request_create_from_raw(const char* pRaw, size_t sz)
{
    if (!pRaw)
        return nullptr;
    auto* p = spore_parser_create();
    auto* m = spore_message_create();
    parseRaw(p, pRaw, sz, m);
    spore_request_t* result = nullptr;
    if (spore_parser_get_type(p) == SPORE_PARSER_TYPE_REQUEST)
    {
        result = new spore_request_t{};
        spore::populateMessage(result->request, m);
        result->request.setRaw(std::string_view(pRaw, sz));
    }
    spore_message_destroy(m);
    spore_parser_destroy(p);
    return result;
}

void spore_request_destroy(spore_request_t* hRequest)
{
    delete hRequest;
}

void spore_request_set_command(spore_request_t* hRequest, const char* pCommand)
{
    if (!hRequest || !pCommand)
        return;
    hRequest->request.setCommand(pCommand);
}

void spore_request_set_handle(spore_request_t* hRequest, const char* pHandle)
{
    if (!hRequest || !pHandle)
        return;
    hRequest->request.setHandle(pHandle);
}

void spore_request_add_arg(spore_request_t* hRequest, const char* pKey, const char* pValue)
{
    if (!hRequest || !pKey || !pValue)
        return;
    hRequest->request.addArg(pKey, pValue);
}

void spore_request_add_flag(spore_request_t* hRequest, const char* pFlag)
{
    if (!hRequest || !pFlag)
        return;
    hRequest->request.addFlag(pFlag);
}

const char* spore_request_get_command(const spore_request_t* hRequest)
{
    if (!hRequest)
        return nullptr;
    return sv(hRequest->request.getCommand());
}

const char* spore_request_get_handle(const spore_request_t* hRequest)
{
    if (!hRequest)
        return nullptr;
    return sv(hRequest->request.getHandle());
}

const char* spore_request_get_arg(const spore_request_t* hRequest, const char* pKey)
{
    if (!hRequest || !pKey)
        return nullptr;
    return sv(hRequest->request.getArg(pKey));
}

bool spore_request_has_flag(const spore_request_t* hRequest, const char* pFlag)
{
    return hRequest && pFlag && hRequest->request.hasFlag(pFlag);
}

void spore_request_send(spore_client_t* hClient, const spore_request_t* hRequest)
{
    if (!hClient)
        return;
    hClient->client.send(hRequest);
}

static void copyRequestIdentity(spore::Message& reply, const spore_request_t* request)
{
    reply.setCommand(request->request.getCommand());
    reply.setHandle(request->request.getHandle());
}

void spore_request_respond(spore_client_t* hClient, const spore_request_t* hRequest)
{
    if (!hClient || !hRequest)
        return;
    spore_response_t response{};
    copyRequestIdentity(response.response, hRequest);
    response.response.serialize();
    hClient->client.sendResponse(&response);
}

void spore_request_respond_error(spore_client_t* hClient,
                                 const spore_request_t* hRequest,
                                 const char* pCode,
                                 const char* pWhat)
{
    if (!hClient || !hRequest || !pCode || !pWhat)
        return;
    spore_response_error_t error{};
    copyRequestIdentity(error.error, hRequest);
    error.error.setCode(pCode);
    error.error.setWhat(pWhat);
    error.error.serialize();
    hClient->client.sendResponseError(&error);
}

spore_stream_result_t spore_request_stream_open(spore_client_t* hClient,
                                                const spore_request_t* hRequest,
                                                const spore_string_view_t* fields,
                                                size_t fieldCount,
                                                spore_stream_t** out)
{
    return spore_stream_open(hClient, hRequest, fields, fieldCount, out);
}

void spore_request_serialize(spore_request_t* hRequest)
{
    if (!hRequest)
        return;
    hRequest->request.serialize();
}

const char* spore_request_get_serialized(const spore_request_t* hRequest)
{
    if (!hRequest)
        return nullptr;
    return hRequest->request.getSerialized();
}

const char* spore_request_get_response(const spore_request_t* hRequest)
{
    if (!hRequest)
        return nullptr;
    return hRequest->request.getResponse();
}

// ============================================================
// response (ok)
// ============================================================

spore_response_t* spore_response_create()
{
    return new spore_response_t{};
}

spore_response_t* spore_response_create_from_request(const spore_request_t* hRequest)
{
    if (!hRequest)
        return nullptr;
    auto* response = spore_response_create();
    copyRequestIdentity(response->response, hRequest);
    return response;
}

spore_response_t* spore_response_create_from_raw(const char* pRaw, size_t sz)
{
    if (!pRaw)
        return nullptr;
    auto* p = spore_parser_create();
    auto* m = spore_message_create();
    parseRaw(p, pRaw, sz, m);
    spore_response_t* result = nullptr;
    if (spore_parser_get_type(p) == SPORE_PARSER_TYPE_RESPONSE)
    {
        result = new spore_response_t{};
        spore::populateMessage(result->response, m);
        result->response.setRaw(std::string_view(pRaw, sz));
    }
    spore_message_destroy(m);
    spore_parser_destroy(p);
    return result;
}

void spore_response_destroy(spore_response_t* hResponse)
{
    delete hResponse;
}

void spore_response_set_handle(spore_response_t* hResponse, const char* pHandle)
{
    if (!hResponse || !pHandle)
        return;
    hResponse->response.setHandle(pHandle);
}

void spore_response_set_command(spore_response_t* hResponse, const char* pCommand)
{
    if (!hResponse || !pCommand)
        return;
    hResponse->response.setCommand(pCommand);
}

void spore_response_add_arg(spore_response_t* hResponse, const char* pKey, const char* pValue)
{
    if (!hResponse || !pKey || !pValue)
        return;
    hResponse->response.addArg(pKey, pValue);
}

void spore_response_add_flag(spore_response_t* hResponse, const char* pFlag)
{
    if (!hResponse || !pFlag)
        return;
    hResponse->response.addFlag(pFlag);
}

const char* spore_response_get_command(const spore_response_t* hResponse)
{
    if (!hResponse)
        return nullptr;
    return sv(hResponse->response.getCommand());
}

const char* spore_response_get_handle(const spore_response_t* hResponse)
{
    if (!hResponse)
        return nullptr;
    return sv(hResponse->response.getHandle());
}

const char* spore_response_get_arg(const spore_response_t* hResponse, const char* pKey)
{
    if (!hResponse || !pKey)
        return nullptr;
    return sv(hResponse->response.getArg(pKey));
}

bool spore_response_has_flag(const spore_response_t* hResponse, const char* pFlag)
{
    return hResponse && pFlag && hResponse->response.hasFlag(pFlag);
}

void spore_response_send(spore_client_t* hClient, const spore_response_t* hResponse)
{
    if (!hClient)
        return;
    hClient->client.sendResponse(hResponse);
}

void spore_response_serialize(spore_response_t* hResponse)
{
    if (!hResponse)
        return;
    hResponse->response.serialize();
}

const char* spore_response_get_serialized(const spore_response_t* hResponse)
{
    if (!hResponse)
        return nullptr;
    return hResponse->response.getSerialized();
}

// ============================================================
// response (error)
// ============================================================

spore_response_error_t* spore_response_error_create()
{
    return new spore_response_error_t{};
}

spore_response_error_t* spore_response_error_create_from_request(const spore_request_t* hRequest,
                                                                const char* pCode,
                                                                const char* pWhat)
{
    if (!hRequest || !pCode || !pWhat)
        return nullptr;
    auto* error = spore_response_error_create();
    copyRequestIdentity(error->error, hRequest);
    error->error.setCode(pCode);
    error->error.setWhat(pWhat);
    return error;
}

spore_response_error_t* spore_response_error_create_from_raw(const char* pRaw, size_t sz)
{
    if (!pRaw)
        return nullptr;
    auto* p = spore_parser_create();
    auto* m = spore_message_create();
    parseRaw(p, pRaw, sz, m);
    spore_response_error_t* result = nullptr;
    if (spore_parser_get_type(p) == SPORE_PARSER_TYPE_RESPONSE)
    {
        result = new spore_response_error_t{};
        spore::populateMessage(result->error, m, true);
        result->error.setRaw(std::string_view(pRaw, sz));
        // extract code and what from the args map into dedicated fields
        size_t n = 0;
        const spore_arg_t* args = spore_message_get_args(m, &n);
        for (size_t i = 0; i < n; ++i)
        {
            if (std::string_view(args[i].pKey) == "code")
                result->error.setCode(args[i].pValue);
            else if (std::string_view(args[i].pKey) == "what")
                result->error.setWhat(args[i].pValue);
        }
    }
    spore_message_destroy(m);
    spore_parser_destroy(p);
    return result;
}

void spore_response_error_destroy(spore_response_error_t* hError)
{
    delete hError;
}

void spore_response_error_set_handle(spore_response_error_t* hError, const char* pHandle)
{
    if (!hError || !pHandle)
        return;
    hError->error.setHandle(pHandle);
}

void spore_response_error_set_command(spore_response_error_t* hError, const char* pCommand)
{
    if (!hError || !pCommand)
        return;
    hError->error.setCommand(pCommand);
}

void spore_response_error_set_code(spore_response_error_t* hError, const char* pCode)
{
    if (!hError || !pCode)
        return;
    hError->error.setCode(pCode);
}

void spore_response_error_set_what(spore_response_error_t* hError, const char* pWhat)
{
    if (!hError || !pWhat)
        return;
    hError->error.setWhat(pWhat);
}

void spore_response_error_add_arg(spore_response_error_t* hError,
                                  const char* pKey,
                                  const char* pValue)
{
    if (!hError || !pKey || !pValue)
        return;
    hError->error.addArg(pKey, pValue);
}

void spore_response_error_add_flag(spore_response_error_t* hError, const char* pFlag)
{
    if (!hError || !pFlag)
        return;
    hError->error.addFlag(pFlag);
}

const char* spore_response_error_get_command(const spore_response_error_t* hError)
{
    if (!hError)
        return nullptr;
    return sv(hError->error.getCommand());
}

const char* spore_response_error_get_handle(const spore_response_error_t* hError)
{
    if (!hError)
        return nullptr;
    return sv(hError->error.getHandle());
}

const char* spore_response_error_get_code(const spore_response_error_t* hError)
{
    if (!hError)
        return nullptr;
    return sv(hError->error.getCode());
}

const char* spore_response_error_get_what(const spore_response_error_t* hError)
{
    if (!hError)
        return nullptr;
    return sv(hError->error.getWhat());
}

const char* spore_response_error_get_arg(const spore_response_error_t* hError, const char* pKey)
{
    if (!hError || !pKey)
        return nullptr;
    return sv(hError->error.getArg(pKey));
}

bool spore_response_error_has_flag(const spore_response_error_t* hError, const char* pFlag)
{
    return hError && pFlag && hError->error.hasFlag(pFlag);
}

void spore_response_error_send(spore_client_t* hClient, const spore_response_error_t* hError)
{
    if (!hClient)
        return;
    hClient->client.sendResponseError(hError);
}

void spore_response_error_serialize(spore_response_error_t* hError)
{
    if (!hError)
        return;
    hError->error.serialize();
}

const char* spore_response_error_get_serialized(const spore_response_error_t* hError)
{
    if (!hError)
        return nullptr;
    return hError->error.getSerialized();
}

// ============================================================
// witness
// ============================================================

spore_witness_t* spore_witness_create()
{
    return new spore_witness_t{};
}

spore_witness_t* spore_witness_create_from_raw(const char* pRaw, size_t sz)
{
    if (!pRaw)
        return nullptr;
    auto* p = spore_parser_create();
    auto* m = spore_message_create();
    parseRaw(p, pRaw, sz, m);
    spore_witness_t* result = nullptr;
    if (spore_parser_get_type(p) == SPORE_PARSER_TYPE_WITNESS)
    {
        result = new spore_witness_t{};
        result->witness.setRaw(std::string_view(pRaw, sz));
        // body is a named arg; remaining args/flags go through populateMessage
        size_t n = 0;
        const spore_arg_t* args = spore_message_get_args(m, &n);
        for (size_t i = 0; i < n; ++i)
        {
            if (std::string_view(args[i].pKey) == "body")
                result->witness.setBody(args[i].pValue);
            else
                result->witness.addArg(args[i].pKey, args[i].pValue);
        }
        size_t nf = 0;
        const char** flags = spore_message_get_flags(m, &nf);
        for (size_t i = 0; i < nf; ++i) result->witness.addFlag(flags[i]);
    }
    spore_message_destroy(m);
    spore_parser_destroy(p);
    return result;
}

void spore_witness_destroy(spore_witness_t* hWitness)
{
    delete hWitness;
}

void spore_witness_set_body(spore_witness_t* hWitness, const char* pBody)
{
    if (!hWitness || !pBody)
        return;
    hWitness->witness.setBody(pBody);
}

void spore_witness_add_arg(spore_witness_t* hWitness, const char* pKey, const char* pValue)
{
    if (!hWitness || !pKey || !pValue)
        return;
    hWitness->witness.addArg(pKey, pValue);
}

void spore_witness_add_flag(spore_witness_t* hWitness, const char* pFlag)
{
    if (!hWitness || !pFlag)
        return;
    hWitness->witness.addFlag(pFlag);
}

const char* spore_witness_get_body(const spore_witness_t* hWitness)
{
    if (!hWitness)
        return nullptr;
    return sv(hWitness->witness.getBody());
}

const char* spore_witness_get_arg(const spore_witness_t* hWitness, const char* pKey)
{
    if (!hWitness || !pKey)
        return nullptr;
    return sv(hWitness->witness.getArg(pKey));
}

bool spore_witness_has_flag(const spore_witness_t* hWitness, const char* pFlag)
{
    return hWitness && pFlag && hWitness->witness.hasFlag(pFlag);
}

void spore_witness_send(spore_client_t* hClient, const spore_witness_t* hWitness)
{
    if (!hClient)
        return;
    hClient->client.sendWitness(hWitness);
}

void spore_witness_serialize(spore_witness_t* hWitness)
{
    if (!hWitness)
        return;
    hWitness->witness.serialize();
}

const char* spore_witness_get_serialized(const spore_witness_t* hWitness)
{
    if (!hWitness)
        return nullptr;
    return hWitness->witness.getSerialized();
}

// ============================================================
// publish
// ============================================================

spore_publish_t* spore_publish_create()
{
    return new spore_publish_t{};
}

spore_publish_t* spore_publish_create_from_raw(const char* pRaw, size_t sz)
{
    if (!pRaw)
        return nullptr;
    auto* p = spore_parser_create();
    auto* m = spore_message_create();
    parseRaw(p, pRaw, sz, m);
    spore_publish_t* result = nullptr;
    if (spore_parser_get_type(p) == SPORE_PARSER_TYPE_PUBLISH)
    {
        result = new spore_publish_t{};
        result->publish.setRaw(std::string_view(pRaw, sz));
        // capability is the topic for publish messages
        if (const char* cap = spore_message_get_capability(m))
            result->publish.setTopic(cap);
        size_t n = 0;
        const spore_arg_t* args = spore_message_get_args(m, &n);
        for (size_t i = 0; i < n; ++i) result->publish.addArg(args[i].pKey, args[i].pValue);
        size_t nf = 0;
        const char** flags = spore_message_get_flags(m, &nf);
        for (size_t i = 0; i < nf; ++i) result->publish.addFlag(flags[i]);
    }
    spore_message_destroy(m);
    spore_parser_destroy(p);
    return result;
}

void spore_publish_destroy(spore_publish_t* hPublish)
{
    delete hPublish;
}

void spore_publish_set_topic(spore_publish_t* hPublish, const char* pTopic)
{
    if (!hPublish || !pTopic)
        return;
    hPublish->publish.setTopic(pTopic);
}

void spore_publish_add_arg(spore_publish_t* hPublish, const char* pKey, const char* pValue)
{
    if (!hPublish || !pKey || !pValue)
        return;
    hPublish->publish.addArg(pKey, pValue);
}

void spore_publish_add_flag(spore_publish_t* hPublish, const char* pFlag)
{
    if (!hPublish || !pFlag)
        return;
    hPublish->publish.addFlag(pFlag);
}

const char* spore_publish_get_topic(const spore_publish_t* hPublish)
{
    if (!hPublish)
        return nullptr;
    return sv(hPublish->publish.getTopic());
}

const char* spore_publish_get_arg(const spore_publish_t* hPublish, const char* pKey)
{
    if (!hPublish || !pKey)
        return nullptr;
    return sv(hPublish->publish.getArg(pKey));
}

bool spore_publish_has_flag(const spore_publish_t* hPublish, const char* pFlag)
{
    return hPublish && pFlag && hPublish->publish.hasFlag(pFlag);
}

void spore_publish_send(spore_client_t* hClient, const spore_publish_t* hPublish)
{
    if (!hClient)
        return;
    hClient->client.sendPublish(hPublish);
}

void spore_publish_serialize(spore_publish_t* hPublish)
{
    if (!hPublish)
        return;
    hPublish->publish.serialize();
}

const char* spore_publish_get_serialized(const spore_publish_t* hPublish)
{
    if (!hPublish)
        return nullptr;
    return hPublish->publish.getSerialized();
}

// ============================================================
// watches
// ============================================================

static bool validWatchToken(const char* token, bool allowLeadingTilde = false)
{
    return token && *token && (allowLeadingTilde || *token != '~') &&
           std::string_view(token).find_first_of(" \t\r\n\v\f:<>=\"'[]{}|") == std::string_view::npos;
}

static spore_watch_t* createWatch(spore_watch_kind_t kind, const char* handle,
                                 const char* capability = nullptr)
{
    if (!validWatchToken(handle, true) ||
        (kind == SPORE_WATCH_ATTACH && !validWatchToken(capability)))
        return nullptr;
    auto* watch = new spore_watch_t{spore::Watch(kind)};
    watch->watch.setHandle(handle);
    if (capability)
        watch->watch.setCommand(capability);
    return watch;
}

spore_watch_t* spore_watch_attach_create(const char* pCapability, const char* pHandle)
{
    return createWatch(SPORE_WATCH_ATTACH, pHandle, pCapability);
}

spore_watch_t* spore_watch_detach_create(const char* pHandle)
{
    return createWatch(SPORE_WATCH_DETACH, pHandle);
}

spore_watch_t* spore_watch_emit_create(const char* pHandle)
{
    return createWatch(SPORE_WATCH_EMIT, pHandle);
}

spore_watch_t* spore_watch_end_create(const char* pHandle)
{
    return createWatch(SPORE_WATCH_END, pHandle);
}

void spore_watch_destroy(spore_watch_t* hWatch)
{
    delete hWatch;
}

bool spore_watch_add_arg(spore_watch_t* hWatch, const char* pKey, const char* pValue)
{
    if (!hWatch || hWatch->watch.getKind() == SPORE_WATCH_DETACH ||
        !validWatchToken(pKey) || !pValue)
        return false;
    hWatch->watch.addArg(pKey, pValue);
    return true;
}

bool spore_watch_add_flag(spore_watch_t* hWatch, const char* pFlag)
{
    if (!hWatch || hWatch->watch.getKind() == SPORE_WATCH_DETACH || !validWatchToken(pFlag))
        return false;
    hWatch->watch.addFlag(pFlag);
    return true;
}

spore_watch_kind_t spore_watch_get_kind(const spore_watch_t* hWatch)
{
    return hWatch ? hWatch->watch.getKind() : SPORE_WATCH_UNKNOWN;
}

const char* spore_watch_get_capability(const spore_watch_t* hWatch)
{
    return hWatch ? sv(hWatch->watch.getCommand()) : nullptr;
}

const char* spore_watch_get_handle(const spore_watch_t* hWatch)
{
    return hWatch ? sv(hWatch->watch.getHandle()) : nullptr;
}

const char* spore_watch_get_arg(const spore_watch_t* hWatch, const char* pKey)
{
    return hWatch && pKey ? hWatch->watch.getArg(pKey).data() : nullptr;
}

bool spore_watch_has_flag(const spore_watch_t* hWatch, const char* pFlag)
{
    return hWatch && pFlag && hWatch->watch.hasFlag(pFlag);
}

void spore_watch_serialize(spore_watch_t* hWatch)
{
    if (hWatch)
        hWatch->watch.serialize();
}

const char* spore_watch_get_serialized(const spore_watch_t* hWatch)
{
    return hWatch ? hWatch->watch.getSerialized() : nullptr;
}

static spore_watch_result_t sendWatchFrame(spore_client_t* client, std::string_view frame)
{
    if (!client || frame.empty())
        return SPORE_WATCH_INVALID_ARGUMENT;
    switch (client->client.sendRawChecked(frame.data(), frame.size()))
    {
        case SPORE_STREAM_OK: return SPORE_WATCH_OK;
        case SPORE_STREAM_NOT_CONNECTED: return SPORE_WATCH_NOT_CONNECTED;
        default: return SPORE_WATCH_SEND_FAILED;
    }
}

spore_watch_result_t spore_watch_send(spore_client_t* hClient, const spore_watch_t* hWatch)
{
    if (!hWatch)
        return SPORE_WATCH_INVALID_ARGUMENT;
    return sendWatchFrame(hClient, hWatch->watch.toWire());
}

spore_watch_result_t spore_watch_accept(spore_client_t* hClient, const spore_watch_t* hAttach)
{
    if (spore_watch_get_kind(hAttach) != SPORE_WATCH_ATTACH)
        return SPORE_WATCH_INVALID_ARGUMENT;
    spore::Response response;
    response.setCommand(hAttach->watch.getCommand());
    response.setHandle(hAttach->watch.getHandle());
    response.serialize();
    return sendWatchFrame(hClient, response.getSerialized());
}

spore_watch_result_t spore_watch_reject(spore_client_t* hClient,
                                        const spore_watch_t* hAttach,
                                        const char* pCode,
                                        const char* pWhat)
{
    if (spore_watch_get_kind(hAttach) != SPORE_WATCH_ATTACH ||
        !validWatchToken(pCode) || !pWhat || !*pWhat)
        return SPORE_WATCH_INVALID_ARGUMENT;
    spore::ResponseError error;
    error.setCommand(hAttach->watch.getCommand());
    error.setHandle(hAttach->watch.getHandle());
    error.setCode(pCode);
    error.setWhat(pWhat);
    error.serialize();
    return sendWatchFrame(hClient, error.getSerialized());
}
