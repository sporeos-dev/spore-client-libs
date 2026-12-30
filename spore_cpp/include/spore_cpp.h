// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#ifndef SPORE_CPP_H
#define SPORE_CPP_H

#include "spore_c.h"
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace spore::cpp
{
    namespace detail
    {
        std::string c_string(std::string_view text);

        inline std::string_view text(const char* data)
        {
            return data ? std::string_view(data) : std::string_view{};
        }

        template<typename T, auto Destroy>
        struct Deleter
        {
            void operator()(T* handle) const noexcept { Destroy(handle); }
        };

        template<typename T, auto Destroy>
        using Handle = std::unique_ptr<T, Deleter<T, Destroy>>;

        // Bind the common message API without exposing C implementation types.
        #define SPORE_CPP_MESSAGE_API(Name, prefix)                           \
            struct Name##Api                                                 \
            {                                                                \
                using Type = prefix##_t;                                     \
                static constexpr auto destroy = prefix##_destroy;            \
                static constexpr auto arg = prefix##_get_arg;                \
                static constexpr auto arg_ids = prefix##_get_arg_ids;         \
                static constexpr auto has_flag = prefix##_has_flag;           \
                static constexpr auto flags = prefix##_get_flags;             \
                static constexpr auto raw = prefix##_get_raw;                 \
                static constexpr auto add_arg = prefix##_add_arg;             \
                static constexpr auto add_flag = prefix##_add_flag;           \
                static constexpr auto serialize = prefix##_serialize;        \
                static constexpr auto serialized = prefix##_get_serialized;   \
            }

        SPORE_CPP_MESSAGE_API(Request, spore_request);
        SPORE_CPP_MESSAGE_API(Response, spore_response);
        SPORE_CPP_MESSAGE_API(ResponseError, spore_response_error);
        SPORE_CPP_MESSAGE_API(Publish, spore_publish);
        SPORE_CPP_MESSAGE_API(Witness, spore_witness);
        SPORE_CPP_MESSAGE_API(Watch, spore_watch);

        #undef SPORE_CPP_MESSAGE_API

        template<typename Api>
        class MessageView
        {
        public:
            using ApiType = Api;
            using Type = typename Api::Type;

            explicit MessageView(const Type* handle) noexcept : handle_(handle) {}
            const Type* native_handle() const noexcept { return handle_; }
            explicit operator bool() const noexcept { return handle_ != nullptr; }

            std::string_view arg(std::string_view key) const
            {
                return text(Api::arg(handle_, c_string(key).c_str()));
            }
            bool has_flag(std::string_view flag) const
            {
                return Api::has_flag(handle_, c_string(flag).c_str());
            }
            std::vector<std::string_view> arg_ids() const { return list(Api::arg_ids); }
            std::vector<std::string_view> flags() const { return list(Api::flags); }
            std::string_view raw() const
            {
                size_t size = 0;
                const auto* data = Api::raw(handle_, &size);
                return data ? std::string_view(data, size) : std::string_view{};
            }

        private:
            template<typename Getter>
            std::vector<std::string_view> list(Getter get) const
            {
                std::vector<const char*> values(get(handle_, nullptr, 0));
                get(handle_, values.data(), values.size());
                return {values.begin(), values.end()};
            }

            const Type* handle_;
        };

        template<typename View>
        class Message
        {
            using Api = typename View::ApiType;
            using Type = typename Api::Type;

        public:
            Type* native_handle() noexcept { return handle_.get(); }
            const Type* native_handle() const noexcept { return handle_.get(); }
            View view() const noexcept { return View(native_handle()); }
            operator View() const noexcept { return view(); }

            auto add_arg(std::string_view key, std::string_view value)
            {
                return Api::add_arg(native_handle(), c_string(key).c_str(), c_string(value).c_str());
            }
            auto add_flag(std::string_view flag)
            {
                return Api::add_flag(native_handle(), c_string(flag).c_str());
            }
            std::string_view serialize()
            {
                Api::serialize(native_handle());
                return text(Api::serialized(native_handle()));
            }

        protected:
            explicit Message(Type* handle) : handle_(handle) {}

        private:
            Handle<Type, Api::destroy> handle_;
        };
    }

    // Views and their text borrow storage from the message or callback.
    class RequestView final : public detail::MessageView<detail::RequestApi>
    {
    public:
        using MessageView::MessageView;
        std::string_view command() const;
        std::string_view handle() const;
        std::string_view response() const;
    };

    class ResponseView final : public detail::MessageView<detail::ResponseApi>
    {
    public:
        using MessageView::MessageView;
        std::string_view command() const;
        std::string_view handle() const;
    };

    class ResponseErrorView final : public detail::MessageView<detail::ResponseErrorApi>
    {
    public:
        using MessageView::MessageView;
        std::string_view command() const;
        std::string_view handle() const;
        std::string_view code() const;
        std::string_view what() const;
    };

    class PublishView final : public detail::MessageView<detail::PublishApi>
    {
    public:
        using MessageView::MessageView;
        std::string_view topic() const;
    };

    class WitnessView final : public detail::MessageView<detail::WitnessApi>
    {
    public:
        using MessageView::MessageView;
        std::string_view body() const;
    };

    using WatchKind = spore_watch_kind_t;
    using WatchResult = spore_watch_result_t;
    using StreamResult = spore_stream_result_t;

    class WatchView final : public detail::MessageView<detail::WatchApi>
    {
    public:
        using MessageView::MessageView;
        WatchKind kind() const;
        std::string_view capability() const;
        std::string_view handle() const;
    };

    class Request final : public detail::Message<RequestView>
    {
        using Message::Message;

    public:
        Request();
        static Request from_raw(std::string_view raw);
        void set_command(std::string_view command);
        void set_handle(std::string_view handle);
    };

    class Response final : public detail::Message<ResponseView>
    {
        using Message::Message;

    public:
        Response();
        static Response from_raw(std::string_view raw);
        static Response from_request(RequestView request);
        void set_command(std::string_view command);
        void set_handle(std::string_view handle);
    };

    class ResponseError final : public detail::Message<ResponseErrorView>
    {
        using Message::Message;

    public:
        ResponseError();
        static ResponseError from_raw(std::string_view raw);
        static ResponseError from_request(RequestView request, std::string_view code,
                                          std::string_view what);
        void set_command(std::string_view command);
        void set_handle(std::string_view handle);
        void set_code(std::string_view code);
        void set_what(std::string_view what);
    };

    class Publish final : public detail::Message<PublishView>
    {
        using Message::Message;

    public:
        Publish();
        static Publish from_raw(std::string_view raw);
        void set_topic(std::string_view topic);
    };

    class Witness final : public detail::Message<WitnessView>
    {
        using Message::Message;

    public:
        Witness();
        static Witness from_raw(std::string_view raw);
        void set_body(std::string_view body);
    };

    class Watch final : public detail::Message<WatchView>
    {
        using Message::Message;

    public:
        static Watch attach(std::string_view capability, std::string_view handle);
        static Watch detach(std::string_view handle);
        static Watch emit(std::string_view handle);
        static Watch end(std::string_view handle);
    };

    class StreamView
    {
    public:
        explicit StreamView(const spore_stream_t* handle) noexcept : handle_(handle) {}
        const spore_stream_t* native_handle() const noexcept { return handle_; }
        std::string_view handle() const;
        std::string_view command() const;
        std::string_view field() const;
        std::string_view text() const;
        std::string_view raw() const;

    private:
        const spore_stream_t* handle_;
    };

    struct StreamOption
    {
        spore_stream_option_kind_t kind;
        std::string_view name;
        std::string_view value{};
    };

    class Stream
    {
    public:
        explicit operator bool() const noexcept { return handle_ != nullptr; }
        spore_stream_t* native_handle() noexcept { return handle_.get(); }
        const spore_stream_t* native_handle() const noexcept { return handle_.get(); }
        StreamView view() const noexcept { return StreamView(native_handle()); }
        [[nodiscard]] StreamResult chunk(std::string_view field, std::string_view text);
        [[nodiscard]] StreamResult close(std::string_view field);
        [[nodiscard]] StreamResult complete();
        [[nodiscard]] StreamResult fail(std::string_view code, std::string_view what);

    private:
        friend class ClientRef;
        explicit Stream(spore_stream_t* handle) : handle_(handle) {}
        detail::Handle<spore_stream_t, spore_stream_destroy> handle_;
    };

    class ClientRef
    {
    public:
        explicit ClientRef(spore_client_t* handle);
        spore_client_t* native_handle() const noexcept { return handle_; }

        void connect() const;
        void disconnect() const;
        bool is_connected() const;
        bool has_error() const;
        std::string_view error_code() const;
        std::string_view error_what() const;
        void listen() const;

        void send(RequestView request) const;
        void send(ResponseView response) const;
        void send(ResponseErrorView error) const;
        void send(PublishView publish) const;
        void send(WitnessView witness) const;
        [[nodiscard]] WatchResult send(WatchView watch) const;
        void send_raw(std::string_view raw) const;
        [[nodiscard]] bool send_and_wait(RequestView request, int timeout_ms = 5000) const;
        void respond(RequestView request) const;
        void respond_error(RequestView request, std::string_view code, std::string_view what) const;
        [[nodiscard]] WatchResult accept_watch(WatchView attach) const;
        [[nodiscard]] WatchResult reject_watch(WatchView attach, std::string_view code,
                                               std::string_view what) const;

        [[nodiscard]] std::pair<StreamResult, Stream> open_stream(
            RequestView request, const std::vector<std::string_view>& fields) const;
        [[nodiscard]] std::pair<StreamResult, Stream> open_stream(
            std::string_view handle, std::string_view capability,
            const std::vector<StreamOption>& options) const;

        spore_handler_t* register_request_handler(spore_request_fn fn) const;
        spore_handler_t* register_response_handler(spore_response_fn fn) const;
        spore_handler_t* register_publish_handler(spore_publish_fn fn) const;
        spore_handler_t* register_witness_handler(spore_witness_fn fn) const;
        spore_handler_t* register_stream_handler(spore_stream_fn fn) const;
        spore_handler_t* register_stream_open_handler(spore_stream_fn fn) const;
        spore_handler_t* register_stream_close_handler(spore_stream_fn fn) const;
        spore_handler_t* register_watch_attach_handler(spore_watch_fn fn) const;
        spore_handler_t* register_watch_detach_handler(spore_watch_fn fn) const;
        spore_handler_t* register_watch_emit_handler(spore_watch_fn fn) const;
        spore_handler_t* register_watch_end_handler(spore_watch_fn fn) const;
        spore_handler_t* register_parse_error_handler(spore_parse_error_fn fn) const;
        void unregister_handler(spore_handler_t* handler) const;
        void set_ready_handler(spore_ready_fn fn) const;

    private:
        spore_client_t* const handle_;
    };

    class Client final : public ClientRef
    {
    public:
        explicit Client(std::string_view node_id);
        ~Client();
        Client(const Client&) = delete;
        Client& operator=(const Client&) = delete;
    };
}

#endif  // SPORE_CPP_H
