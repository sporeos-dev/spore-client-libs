// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "spore_cpp.h"
#include <stdexcept>

namespace spore::cpp
{
    namespace
    {
        template<typename T>
        T* require(T* handle, const char* what)
        {
            if (!handle)
                throw std::invalid_argument(what);
            return handle;
        }

        spore_string_view_t c_view(std::string_view text)
        {
            return {text.data(), text.size()};
        }
    }

    std::string detail::c_string(std::string_view text)
    {
        if (text.find('\0') != std::string_view::npos)
            throw std::invalid_argument("Spore C string input contains a NUL byte");
        return std::string(text);
    }

    using detail::c_string;

    std::string_view RequestView::command() const { return detail::text(spore_request_get_command(native_handle())); }
    std::string_view RequestView::handle() const { return detail::text(spore_request_get_handle(native_handle())); }
    std::string_view RequestView::response() const { return detail::text(spore_request_get_response(native_handle())); }

    std::string_view ResponseView::command() const { return detail::text(spore_response_get_command(native_handle())); }
    std::string_view ResponseView::handle() const { return detail::text(spore_response_get_handle(native_handle())); }

    std::string_view ResponseErrorView::command() const
    {
        return detail::text(spore_response_error_get_command(native_handle()));
    }
    std::string_view ResponseErrorView::handle() const
    {
        return detail::text(spore_response_error_get_handle(native_handle()));
    }
    std::string_view ResponseErrorView::code() const
    {
        return detail::text(spore_response_error_get_code(native_handle()));
    }
    std::string_view ResponseErrorView::what() const
    {
        return detail::text(spore_response_error_get_what(native_handle()));
    }

    std::string_view PublishView::topic() const { return detail::text(spore_publish_get_topic(native_handle())); }
    std::string_view WitnessView::body() const { return detail::text(spore_witness_get_body(native_handle())); }
    WatchKind WatchView::kind() const { return spore_watch_get_kind(native_handle()); }
    std::string_view WatchView::capability() const { return detail::text(spore_watch_get_capability(native_handle())); }
    std::string_view WatchView::handle() const { return detail::text(spore_watch_get_handle(native_handle())); }

    Request::Request() : Message(spore_request_create()) {}
    Response::Response() : Message(spore_response_create()) {}
    ResponseError::ResponseError() : Message(spore_response_error_create()) {}
    Publish::Publish() : Message(spore_publish_create()) {}
    Witness::Witness() : Message(spore_witness_create()) {}

    Request Request::from_raw(std::string_view raw)
    {
        return Request(require(spore_request_create_from_raw(raw.data(), raw.size()), "invalid Spore request"));
    }
    Response Response::from_raw(std::string_view raw)
    {
        return Response(require(spore_response_create_from_raw(raw.data(), raw.size()), "invalid Spore response"));
    }
    ResponseError ResponseError::from_raw(std::string_view raw)
    {
        return ResponseError(require(spore_response_error_create_from_raw(raw.data(), raw.size()),
                                     "invalid Spore error response"));
    }
    Publish Publish::from_raw(std::string_view raw)
    {
        return Publish(require(spore_publish_create_from_raw(raw.data(), raw.size()), "invalid Spore publish"));
    }
    Witness Witness::from_raw(std::string_view raw)
    {
        return Witness(require(spore_witness_create_from_raw(raw.data(), raw.size()), "invalid Spore witness"));
    }

    Response Response::from_request(RequestView request)
    {
        return Response(require(spore_response_create_from_request(request.native_handle()), "missing Spore request"));
    }
    ResponseError ResponseError::from_request(RequestView request, std::string_view code, std::string_view what)
    {
        return ResponseError(require(spore_response_error_create_from_request(
            request.native_handle(), c_string(code).c_str(), c_string(what).c_str()), "missing Spore request"));
    }

    void Request::set_command(std::string_view command)
    {
        spore_request_set_command(native_handle(), c_string(command).c_str());
    }
    void Request::set_handle(std::string_view handle)
    {
        spore_request_set_handle(native_handle(), c_string(handle).c_str());
    }
    void Response::set_command(std::string_view command)
    {
        spore_response_set_command(native_handle(), c_string(command).c_str());
    }
    void Response::set_handle(std::string_view handle)
    {
        spore_response_set_handle(native_handle(), c_string(handle).c_str());
    }
    void ResponseError::set_command(std::string_view command)
    {
        spore_response_error_set_command(native_handle(), c_string(command).c_str());
    }
    void ResponseError::set_handle(std::string_view handle)
    {
        spore_response_error_set_handle(native_handle(), c_string(handle).c_str());
    }
    void ResponseError::set_code(std::string_view code)
    {
        spore_response_error_set_code(native_handle(), c_string(code).c_str());
    }
    void ResponseError::set_what(std::string_view what)
    {
        spore_response_error_set_what(native_handle(), c_string(what).c_str());
    }
    void Publish::set_topic(std::string_view topic)
    {
        spore_publish_set_topic(native_handle(), c_string(topic).c_str());
    }
    void Witness::set_body(std::string_view body)
    {
        spore_witness_set_body(native_handle(), c_string(body).c_str());
    }

    Watch Watch::attach(std::string_view capability, std::string_view handle)
    {
        return Watch(require(spore_watch_attach_create(c_string(capability).c_str(), c_string(handle).c_str()),
                             "invalid Spore watch capability or handle"));
    }
    Watch Watch::detach(std::string_view handle)
    {
        return Watch(require(spore_watch_detach_create(c_string(handle).c_str()), "invalid Spore watch handle"));
    }
    Watch Watch::emit(std::string_view handle)
    {
        return Watch(require(spore_watch_emit_create(c_string(handle).c_str()), "invalid Spore watch handle"));
    }
    Watch Watch::end(std::string_view handle)
    {
        return Watch(require(spore_watch_end_create(c_string(handle).c_str()), "invalid Spore watch handle"));
    }

    std::string_view StreamView::handle() const { return detail::text(spore_stream_get_handle(handle_)); }
    std::string_view StreamView::command() const { return detail::text(spore_stream_get_command(handle_)); }
    std::string_view StreamView::field() const { return detail::text(spore_stream_get_field(handle_)); }
    std::string_view StreamView::raw() const { return detail::text(spore_stream_get_raw(handle_)); }
    std::string_view StreamView::text() const
    {
        size_t size = 0;
        const auto* data = spore_stream_get_text(handle_, &size);
        return data ? std::string_view(data, size) : std::string_view{};
    }

    StreamResult Stream::chunk(std::string_view field, std::string_view text)
    {
        return spore_stream_chunk(handle_.get(), c_view(field), c_view(text));
    }
    StreamResult Stream::close(std::string_view field)
    {
        return spore_stream_close(handle_.get(), c_view(field));
    }
    StreamResult Stream::complete() { return spore_stream_complete(handle_.get()); }
    StreamResult Stream::fail(std::string_view code, std::string_view what)
    {
        return spore_stream_fail(handle_.get(), c_view(code), c_view(what));
    }

    Client::Client(std::string_view node_id) : ClientRef(spore_client_create(c_string(node_id).c_str())) {}
    Client::~Client() { spore_client_destroy(native_handle()); }

    ClientRef::ClientRef(spore_client_t* handle) : handle_(require(handle, "missing Spore client")) {}
    void ClientRef::connect() const { spore_client_connect(handle_); }
    void ClientRef::disconnect() const { spore_client_disconnect(handle_); }
    bool ClientRef::is_connected() const { return spore_client_is_connected(handle_); }
    bool ClientRef::has_error() const { return spore_client_has_error(handle_); }
    std::string_view ClientRef::error_code() const { return detail::text(spore_client_get_error_code(handle_)); }
    std::string_view ClientRef::error_what() const { return detail::text(spore_client_get_error_what(handle_)); }
    void ClientRef::listen() const { spore_client_listen(handle_); }

    void ClientRef::send(RequestView request) const { spore_request_send(handle_, request.native_handle()); }
    void ClientRef::send(ResponseView response) const { spore_response_send(handle_, response.native_handle()); }
    void ClientRef::send(ResponseErrorView error) const { spore_response_error_send(handle_, error.native_handle()); }
    void ClientRef::send(PublishView publish) const { spore_publish_send(handle_, publish.native_handle()); }
    void ClientRef::send(WitnessView witness) const { spore_witness_send(handle_, witness.native_handle()); }
    WatchResult ClientRef::send(WatchView watch) const { return spore_watch_send(handle_, watch.native_handle()); }
    void ClientRef::send_raw(std::string_view raw) const
    {
        spore_client_send_raw(handle_, raw.empty() ? "" : raw.data(), raw.size());
    }
    bool ClientRef::send_and_wait(RequestView request, int timeout_ms) const
    {
        return spore_client_send_and_wait(handle_, request.native_handle(), timeout_ms);
    }
    void ClientRef::respond(RequestView request) const { spore_request_respond(handle_, request.native_handle()); }
    void ClientRef::respond_error(RequestView request, std::string_view code, std::string_view what) const
    {
        spore_request_respond_error(handle_, request.native_handle(), c_string(code).c_str(), c_string(what).c_str());
    }
    WatchResult ClientRef::accept_watch(WatchView attach) const
    {
        return spore_watch_accept(handle_, attach.native_handle());
    }
    WatchResult ClientRef::reject_watch(WatchView attach, std::string_view code, std::string_view what) const
    {
        return spore_watch_reject(handle_, attach.native_handle(), c_string(code).c_str(), c_string(what).c_str());
    }

    std::pair<StreamResult, Stream> ClientRef::open_stream(RequestView request,
                                                           const std::vector<std::string_view>& fields) const
    {
        std::vector<spore_string_view_t> names;
        names.reserve(fields.size());
        for (auto field : fields)
            names.push_back(c_view(field));
        spore_stream_t* stream = nullptr;
        const auto result = spore_stream_open(handle_, request.native_handle(), names.data(), names.size(), &stream);
        return {result, Stream(stream)};
    }
    std::pair<StreamResult, Stream> ClientRef::open_stream(std::string_view handle, std::string_view capability,
                                                           const std::vector<StreamOption>& options) const
    {
        std::vector<spore_stream_option_t> native;
        native.reserve(options.size());
        for (const auto& option : options)
            native.push_back({option.kind, c_view(option.name), c_view(option.value)});
        spore_stream_t* stream = nullptr;
        const auto result = spore_stream_open_with_options(handle_, c_view(handle), c_view(capability),
                                                           native.data(), native.size(), &stream);
        return {result, Stream(stream)};
    }

    #define SPORE_CPP_REGISTER(name, type)                                     \
        spore_handler_t* ClientRef::register_##name##_handler(type fn) const  \
        {                                                                     \
            return spore_client_register_##name##_handler(handle_, fn);        \
        }

    SPORE_CPP_REGISTER(request, spore_request_fn)
    SPORE_CPP_REGISTER(response, spore_response_fn)
    SPORE_CPP_REGISTER(publish, spore_publish_fn)
    SPORE_CPP_REGISTER(witness, spore_witness_fn)
    SPORE_CPP_REGISTER(stream, spore_stream_fn)
    SPORE_CPP_REGISTER(stream_open, spore_stream_fn)
    SPORE_CPP_REGISTER(stream_close, spore_stream_fn)
    SPORE_CPP_REGISTER(watch_attach, spore_watch_fn)
    SPORE_CPP_REGISTER(watch_detach, spore_watch_fn)
    SPORE_CPP_REGISTER(watch_emit, spore_watch_fn)
    SPORE_CPP_REGISTER(watch_end, spore_watch_fn)
    SPORE_CPP_REGISTER(parse_error, spore_parse_error_fn)

    #undef SPORE_CPP_REGISTER

    void ClientRef::unregister_handler(spore_handler_t* handler) const
    {
        spore_client_unregister_handler(handle_, handler);
    }
    void ClientRef::set_ready_handler(spore_ready_fn fn) const { spore_client_set_ready_handler(handle_, fn); }
}
