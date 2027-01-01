// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "defs.h"
#include "parsed_message_util.h"
#include "spore_parser.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstring>
#include <string>
#include <iostream>

#if defined(_WIN32)
    #include <winsock2.h>
    #include <afunix.h>
    #pragma comment(lib, "ws2_32.lib")
    #define SPORE_CLOSE(fd) closesocket(fd)
    #define SPORE_WRITE(fd, buf, len) ::send(fd, buf, (int)(len), 0)
    #define SPORE_READ(fd, buf, len) ::recv(fd, buf, (int)(len), 0)
#else
    #include <sys/socket.h>
    #include <sys/un.h>
    #include <unistd.h>
    #define SPORE_CLOSE(fd) ::close(fd)
    #if defined(MSG_NOSIGNAL)
        #define SPORE_WRITE(fd, buf, len) ::send(fd, buf, len, MSG_NOSIGNAL)
    #else
        #define SPORE_WRITE(fd, buf, len) ::write(fd, buf, len)
    #endif
    #define SPORE_READ(fd, buf, len) ::read(fd, buf, len)
#endif

namespace spore
{
    Client::Connection::~Connection()
    {
        if (fd != kInvalidSocket)
            SPORE_CLOSE(fd);
    }

    void Client::Connection::shutdown()
    {
#if defined(_WIN32)
        ::shutdown(fd, SD_BOTH);
#else
        ::shutdown(fd, SHUT_RDWR);
#endif
    }

    Client::Client(std::string_view id) : nodeId(id)
    {
    }

    Client::~Client()
    {
        disconnect();
        for (auto* h : requestHandlers) delete h;
        for (auto* h : guardHandlers) delete h;
        for (auto* h : mutateHandlers) delete h;
        for (auto* h : responseHandlers) delete h;
        for (auto* h : streamHandlers) delete h;
        for (auto* h : streamOpenHandlers) delete h;
        for (auto* h : streamCloseHandlers) delete h;
        for (auto* h : watchHandlers) delete h;
        for (auto* h : witnessHandlers) delete h;
        for (auto* h : publishHandlers) delete h;
        for (auto* h : parseErrorHandlers) delete h;
    }

    void Client::clearError()
    {
        std::lock_guard<std::mutex> lk(errorMu);
        errorCode.clear();
        errorWhat.clear();
    }

    void Client::error(std::string_view code, std::string_view what)
    {
        std::lock_guard<std::mutex> lk(errorMu);
        errorCode = code;
        errorWhat = what;
    }

    bool Client::hasError() const
    {
        std::lock_guard<std::mutex> lk(errorMu);
        return !errorCode.empty();
    }
    std::string_view Client::getErrorCode() const
    {
        thread_local std::string snapshot;
        std::lock_guard<std::mutex> lk(errorMu);
        snapshot = errorCode;
        return snapshot;
    }
    std::string_view Client::getErrorWhat() const
    {
        thread_local std::string snapshot;
        std::lock_guard<std::mutex> lk(errorMu);
        snapshot = errorWhat;
        return snapshot;
    }
    bool Client::isConnected() const
    {
        return connected;
    }

    std::string Client::defaultSocketPath()
    {
#if defined(__APPLE__)
        return "/Library/Application Support/spore-os/spore.sock";
#elif defined(__linux__)
        return "/var/lib/spore-os/spore.sock";
#elif defined(_WIN32)
        const char* base = std::getenv("ProgramData");
        if (base && *base)
            return std::string(base) + R"(\spore-os\spore.sock)";
        return R"(C:\ProgramData\spore-os\spore.sock)";
#else
        return "/tmp/spore.sock";
#endif
    }

    void Client::connect(const char* socketPath)
    {
        std::lock_guard<std::mutex> lk(connectionMu);
        clearError();
        if (connection)
        {
            error("AlreadyConnected", "client is already connected");
            return;
        }

        const std::string path = socketPath ? socketPath : defaultSocketPath();
        struct sockaddr_un addr{};
        if (path.empty() || path.size() >= sizeof(addr.sun_path))
        {
            error("InvalidSocketPath", "socket path is empty or too long");
            return;
        }

#if defined(_WIN32)
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

        auto conn = std::make_shared<Connection>();
        const auto fd = conn->fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd == kInvalidSocket)
        {
            error("ConnectFailed", "failed to create socket");
            return;
        }

#if defined(SO_NOSIGPIPE)
        int noSigpipe = 1;
        if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &noSigpipe, sizeof(noSigpipe)) != 0)
        {
            error("ConnectFailed", "failed to configure socket");
            return;
        }
#endif

        addr.sun_family = AF_UNIX;
        std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);

        if (::connect(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0)
        {
            error("ConnectFailed", "failed to connect to daemon at " + path);
            return;
        }

        if (!handshake(fd))
            return;

        connection = std::move(conn);
        connected = true;
    }

    bool Client::handshake(socket_t fd)
    {
        // Set 5 second read timeout (matches Go handshakeTimeout).
#if defined(_WIN32)
        DWORD tv = 5000;
        setsockopt(fd,
                   SOL_SOCKET,
                   SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&tv),
                   sizeof(tv));
#else
        struct timeval tv{ 5, 0 };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif

        std::string msg = nodeId + "\n";
        if (SPORE_WRITE(fd, msg.c_str(), msg.size()) < 0)
        {
            error("HandshakeFailed", "failed to send node id");
            return false;
        }

        // Read until newline, up to 63 bytes.
        char buf[64] = {};
        size_t pos = 0;
        while (pos < sizeof(buf) - 1)
        {
            auto n = SPORE_READ(fd, buf + pos, 1);
            if (n <= 0)
            {
                error("HandshakeFailed", "no response from daemon");
                return false;
            }
            if (buf[pos] == '\n')
                break;
            pos++;
        }

        // Clear timeout.
#if defined(_WIN32)
        tv = 0;
        setsockopt(fd,
                   SOL_SOCKET,
                   SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&tv),
                   sizeof(tv));
#else
        tv = { 0, 0 };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif

        std::string response(buf);
        while (!response.empty() && (response.back() == '\n' || response.back() == '\r'))
            response.pop_back();

        if (response != "OK")
        {
            error("HandshakeFailed", response);
            return false;
        }
        return true;
    }

    void Client::disconnect()
    {
        std::shared_ptr<Connection> conn;
        {
            std::lock_guard<std::mutex> lk(connectionMu);
            clearError();
            conn = std::move(connection);
            connected = false;
        }
        // Wake in-flight I/O before the last owner closes the descriptor.
        if (conn)
            conn->shutdown();
    }

    // --- Handler registration ---

    spore_handler_t* Client::registerRequestHandler(spore_request_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::request;
        h->id = nextId++;
        h->onRequest = fn;
        requestHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerGuardHandler(spore_request_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::guard;
        h->id = nextId++;
        h->onRequest = fn;
        std::lock_guard<std::mutex> lk(guardHandlersMu);
        guardHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerMutateHandler(spore_request_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::mutate;
        h->id = nextId++;
        h->onRequest = fn;
        std::lock_guard<std::mutex> lk(mutateHandlersMu);
        mutateHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerResponseHandler(spore_response_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::response;
        h->id = nextId++;
        h->onResponse = fn;
        responseHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerStreamHandler(spore_stream_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::stream;
        h->id = nextId++;
        h->onStream = fn;
        std::lock_guard<std::mutex> lk(streamHandlersMu);
        streamHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerStreamOpenHandler(spore_stream_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::stream_open;
        h->id = nextId++;
        h->onStream = fn;
        std::lock_guard<std::mutex> lk(streamHandlersMu);
        streamOpenHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerStreamCloseHandler(spore_stream_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::stream_close;
        h->id = nextId++;
        h->onStream = fn;
        std::lock_guard<std::mutex> lk(streamHandlersMu);
        streamCloseHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerWatchHandler(spore_watch_kind_t kind, spore_watch_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::watch;
        h->id = nextId++;
        h->watchKind = kind;
        h->onWatch = fn;
        std::lock_guard<std::mutex> lk(watchHandlersMu);
        watchHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerWitnessHandler(spore_witness_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::witness;
        h->id = nextId++;
        h->onWitness = fn;
        witnessHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerPublishHandler(spore_publish_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::publish;
        h->id = nextId++;
        h->onPublish = fn;
        publishHandlers.push_back(h);
        return h;
    }

    spore_handler_t* Client::registerParseErrorHandler(spore_parse_error_fn fn)
    {
        auto* h = new spore_handler_t{};
        h->type = spore_handler_t::type_t::parse_error;
        h->id = nextId++;
        h->onParseError = fn;
        parseErrorHandlers.push_back(h);
        return h;
    }

    void Client::unregisterHandler(spore_handler_t* hHandler)
    {
        if (!hHandler)
            return;

        auto erase = [&](std::vector<spore_handler_t*>& list)
        {
            auto it = std::find(list.begin(), list.end(), hHandler);
            if (it != list.end())
            {
                list.erase(it);
                delete hHandler;
            }
        };

        switch (hHandler->type)
        {
            case spore_handler_t::type_t::request:
                erase(requestHandlers);
                break;
            case spore_handler_t::type_t::guard:
            {
                std::lock_guard<std::mutex> lk(guardHandlersMu);
                erase(guardHandlers);
                break;
            }
            case spore_handler_t::type_t::mutate:
            {
                std::lock_guard<std::mutex> lk(mutateHandlersMu);
                erase(mutateHandlers);
                break;
            }
            case spore_handler_t::type_t::response:
                erase(responseHandlers);
                break;
            case spore_handler_t::type_t::stream:
            {
                std::lock_guard<std::mutex> lk(streamHandlersMu);
                erase(streamHandlers);
                break;
            }
            case spore_handler_t::type_t::stream_open:
            {
                std::lock_guard<std::mutex> lk(streamHandlersMu);
                erase(streamOpenHandlers);
                break;
            }
            case spore_handler_t::type_t::stream_close:
            {
                std::lock_guard<std::mutex> lk(streamHandlersMu);
                erase(streamCloseHandlers);
                break;
            }
            case spore_handler_t::type_t::watch:
            {
                std::lock_guard<std::mutex> lk(watchHandlersMu);
                erase(watchHandlers);
                break;
            }
            case spore_handler_t::type_t::witness:
                erase(witnessHandlers);
                break;
            case spore_handler_t::type_t::publish:
                erase(publishHandlers);
                break;
            case spore_handler_t::type_t::parse_error:
                erase(parseErrorHandlers);
                break;
        }
    }

    // --- Wire sends ---

    void Client::writeRaw(const char* data, size_t len)
    {
        auto result = sendRawChecked(data, len);
        if (result == SPORE_STREAM_NOT_CONNECTED)
            error("NotConnected", "client is not connected");
        else if (result != SPORE_STREAM_OK)
            error("SendFailed", "failed to write to socket");
    }

    spore_stream_result_t Client::sendRawChecked(const char* data, size_t len)
    {
        std::shared_ptr<Connection> conn;
        {
            std::lock_guard<std::mutex> lk(connectionMu);
            conn = connection;
        }
        return conn ? sendOn(*conn, data, len) : SPORE_STREAM_NOT_CONNECTED;
    }

    spore_stream_result_t Client::sendOn(Connection& conn, const char* data, size_t len)
    {
        std::lock_guard<std::mutex> lk(conn.writeMu);
        const bool needsNewline = len == 0 || data[len - 1] != '\n';
        while (len > 0)
        {
            const auto count = static_cast<int>((std::min)(len, static_cast<size_t>(INT_MAX)));
            auto n = SPORE_WRITE(conn.fd, data, count);
            if (n <= 0)
                return SPORE_STREAM_SEND_FAILED;
            data += n;
            len -= n;
        }
        if (needsNewline && SPORE_WRITE(conn.fd, "\n", 1) != 1)
            return SPORE_STREAM_SEND_FAILED;
        return SPORE_STREAM_OK;
    }

    void Client::send(const spore_request_t* hRequest)
    {
        clearError();
        if (!connected)
        {
            error("NotConnected", "client is not connected");
            return;
        }
        if (!hRequest)
        {
            error("NullArgument", "hRequest is null");
            return;
        }
        hRequest->request.serialize();
        const char* wire = hRequest->request.getSerialized();
        if (wire)
            writeRaw(wire, std::strlen(wire));
    }

    void Client::sendResponse(const spore_response_t* hResponse)
    {
        clearError();
        if (!connected)
        {
            error("NotConnected", "client is not connected");
            return;
        }
        if (!hResponse)
        {
            error("NullArgument", "hResponse is null");
            return;
        }
        hResponse->response.serialize();
        const char* wire = hResponse->response.getSerialized();
        if (wire)
            writeRaw(wire, std::strlen(wire));
    }

    void Client::sendResponseError(const spore_response_error_t* hError)
    {
        clearError();
        if (!connected)
        {
            error("NotConnected", "client is not connected");
            return;
        }
        if (!hError)
        {
            error("NullArgument", "hError is null");
            return;
        }
        hError->error.serialize();
        const char* wire = hError->error.getSerialized();
        if (wire)
            writeRaw(wire, std::strlen(wire));
    }

    void Client::sendWitness(const spore_witness_t* hWitness)
    {
        clearError();
        if (!connected)
        {
            error("NotConnected", "client is not connected");
            return;
        }
        if (!hWitness)
        {
            error("NullArgument", "hWitness is null");
            return;
        }
        hWitness->witness.serialize();
        const char* wire = hWitness->witness.getSerialized();
        if (wire)
            writeRaw(wire, std::strlen(wire));
    }

    void Client::sendPublish(const spore_publish_t* hPublish)
    {
        clearError();
        if (!connected)
        {
            error("NotConnected", "client is not connected");
            return;
        }
        if (!hPublish)
        {
            error("NullArgument", "hPublish is null");
            return;
        }
        hPublish->publish.serialize();
        const char* wire = hPublish->publish.getSerialized();
        if (wire)
            writeRaw(wire, std::strlen(wire));
    }

    void Client::setReadyHandler(spore_ready_fn fn)
    {
        std::lock_guard<std::mutex> lk(connectionMu);
        readyFn = fn;
    }

    static spore_watch_kind_t watchKind(spore_parser_type_t type)
    {
        switch (type)
        {
            case SPORE_PARSER_TYPE_WATCH_ATTACH: return SPORE_WATCH_ATTACH;
            case SPORE_PARSER_TYPE_WATCH_DETACH: return SPORE_WATCH_DETACH;
            case SPORE_PARSER_TYPE_WATCH_EMIT:   return SPORE_WATCH_EMIT;
            case SPORE_PARSER_TYPE_WATCH_END:    return SPORE_WATCH_END;
            default: return SPORE_WATCH_UNKNOWN;
        }
    }

    void Client::listen()
    {
        std::shared_ptr<Connection> conn;
        spore_ready_fn onReady;
        {
            std::lock_guard<std::mutex> lk(connectionMu);
            clearError();
            conn = connection;
            if (!conn)
            {
                error("NotConnected", "client is not connected");
                return;
            }
            if (conn->listening)
            {
                error("AlreadyListening", "client already has a listener");
                return;
            }
            conn->listening = true;
            onReady = readyFn;
        }

        std::thread readyThread([this, &conn, onReady] {
            if (onReady && !onReady(self))
            {
                spore_witness_t w;
                w.witness.setBody("ready handler failed, READY not sent");
                w.witness.serialize();
                sendOn(*conn, w.witness.getSerialized(), std::strlen(w.witness.getSerialized()));
                return;
            }
            sendOn(*conn, "READY", 5);
        });

        std::string buf;
        buf.reserve(4096);
        char tmp[1024];

        spore_parser_t* parser = nullptr;
        spore_message_t* msg = nullptr;

        while (true)
        {
            auto n = SPORE_READ(conn->fd, tmp, sizeof(tmp));
            if (n <= 0)
                break;

            buf.append(tmp, static_cast<size_t>(n));

            std::string::size_type pos;
            while ((pos = buf.find('\n')) != std::string::npos)
            {
                std::string rawLine = buf.substr(0, pos + 1);
                std::string line = buf.substr(0, pos);
                buf.erase(0, pos + 1);

                // strip \r for Windows line endings
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();

                if (line.empty())
                    continue;

                if (parser)
                {
                    spore_parser_destroy(parser);
                    parser = nullptr;
                }
                if (msg)
                {
                    spore_message_destroy(msg);
                    msg = nullptr;
                }
                parser = spore_parser_create();
                msg = spore_message_create();

                spore_parse(parser, line.c_str(), line.size(), msg);
                spore_validate(parser, msg);
                if (spore_parser_has_error(parser))
                {
                    for (auto* h : parseErrorHandlers)
                        h->onParseError(self,
                                        spore_parser_get_error_code(parser),
                                        spore_parser_get_error_what(parser),
                                        line.c_str());
                    continue;
                }

                switch (spore_parser_get_type(parser))
                {
                    case SPORE_PARSER_TYPE_STREAM:
                    case SPORE_PARSER_TYPE_STREAM_OPEN:
                    case SPORE_PARSER_TYPE_STREAM_CLOSE:
                    {
                        const auto type = spore_parser_get_type(parser);
                        size_t size = 0;
                        const char* text = spore_message_get_stream_text(msg, &size);
                        const char* handle = spore_message_get_handle(msg);
                        const char* command = spore_message_get_capability(msg);
                        std::vector<spore_stream_fn> handlers;
                        {
                            std::lock_guard<std::mutex> lk(streamHandlersMu);
                            const auto& list = type == SPORE_PARSER_TYPE_STREAM_OPEN ? streamOpenHandlers :
                                               type == SPORE_PARSER_TYPE_STREAM_CLOSE ? streamCloseHandlers :
                                               streamHandlers;
                            for (auto* h : list) handlers.push_back(h->onStream);
                        }
                        size_t count = 0;
                        const char** fields = type == SPORE_PARSER_TYPE_STREAM_OPEN
                            ? spore_message_get_stream_fields(msg, &count) : nullptr;
                        if (type != SPORE_PARSER_TYPE_STREAM_OPEN)
                            count = 1;
                        for (size_t i = 0; i < count; ++i)
                        {
                            const char* field = fields ? fields[i] : spore_message_get_stream_field(msg);
                            spore_stream_t stream{Stream(handle ? handle : "", field ? field : "",
                                std::string_view(text, size), command ? command : "", line)};
                            for (auto fn : handlers) fn(self, &stream);
                        }
                        break;
                    }
                    case SPORE_PARSER_TYPE_WATCH_ATTACH:
                    case SPORE_PARSER_TYPE_WATCH_DETACH:
                    case SPORE_PARSER_TYPE_WATCH_EMIT:
                    case SPORE_PARSER_TYPE_WATCH_END:
                    {
                        const auto kind = watchKind(spore_parser_get_type(parser));
                        std::vector<spore_watch_fn> handlers;
                        {
                            std::lock_guard<std::mutex> lk(watchHandlersMu);
                            for (auto* h : watchHandlers)
                                if (h->watchKind == kind) handlers.push_back(h->onWatch);
                        }
                        if (!handlers.empty())
                        {
                            spore_watch_t watch{Watch(kind)};
                            watch.watch.setRaw(rawLine);
                            populateMessage(watch.watch, msg);
                            for (auto fn : handlers) fn(self, &watch);
                        }
                        break;
                    }
                    case SPORE_PARSER_TYPE_GUARD_CHECK:
                    case SPORE_PARSER_TYPE_MUTATE:
                    case SPORE_PARSER_TYPE_REQUEST:
                    {
                        spore_request_t req{};
                        req.request.setRaw(rawLine);
                        req.request.setCommand(spore_message_get_capability(msg)
                                                   ? spore_message_get_capability(msg)
                                                   : "");
                        req.request.setHandle(
                            spore_message_get_handle(msg) ? spore_message_get_handle(msg) : "");
                        size_t na = 0;
                        const spore_arg_t* args = spore_message_get_args(msg, &na);
                        for (size_t i = 0; i < na; ++i)
                            req.request.addArg(args[i].pKey, args[i].pValue);
                        size_t nf = 0;
                        const char** flags = spore_message_get_flags(msg, &nf);
                        for (size_t i = 0; i < nf; ++i) req.request.addFlag(flags[i]);
                        if (spore_parser_get_type(parser) == SPORE_PARSER_TYPE_GUARD_CHECK)
                        {
                            std::vector<spore_request_fn> handlers;
                            {
                                std::lock_guard<std::mutex> lk(guardHandlersMu);
                                for (auto* h : guardHandlers) handlers.push_back(h->onRequest);
                            }
                            for (auto fn : handlers) fn(self, &req);
                        }
                        else if (spore_parser_get_type(parser) == SPORE_PARSER_TYPE_MUTATE)
                        {
                            std::vector<spore_request_fn> handlers;
                            {
                                std::lock_guard<std::mutex> lk(mutateHandlersMu);
                                for (auto* h : mutateHandlers) handlers.push_back(h->onRequest);
                            }
                            for (auto fn : handlers) fn(self, &req);
                        }
                        else
                        {
                            for (auto* h : requestHandlers) h->onRequest(self, &req);
                        }
                        break;
                    }
                    case SPORE_PARSER_TYPE_RESPONSE:
                    {
                        {
                            const char* handle = spore_message_get_handle(msg);
                            std::lock_guard<std::mutex> lk(waitMu);
                            auto it = waiters.find(handle ? handle : "");
                            if (it != waiters.end())
                            {
                                it->second->raw = rawLine;
                                it->second->done = true;
                                it->second->cv.notify_one();
                                waiters.erase(it);
                                break;
                            }
                        }

                        // Determine ok vs error by checking flags
                        size_t nf = 0;
                        const char** flags = spore_message_get_flags(msg, &nf);
                        bool isError = false;
                        for (size_t i = 0; i < nf; ++i)
                            if (std::string_view(flags[i]) == "error")
                            {
                                isError = true;
                                break;
                            }

                        if (isError)
                        {
                            spore_response_error_t err{};
                            err.error.setRaw(rawLine);
                            err.error.setCommand(spore_message_get_capability(msg));
                            err.error.setHandle(spore_message_get_handle(msg));
                            size_t na = 0;
                            const spore_arg_t* args = spore_message_get_args(msg, &na);
                            for (size_t i = 0; i < na; ++i)
                            {
                                std::string_view k(args[i].pKey);
                                if (k == "code")
                                    err.error.setCode(args[i].pValue);
                                else if (k == "what")
                                    err.error.setWhat(args[i].pValue);
                                else
                                    err.error.addArg(args[i].pKey, args[i].pValue);
                            }
                            for (size_t i = 0; i < nf; ++i) err.error.addFlag(flags[i]);
                            for (auto* h : responseHandlers) h->onResponse(self, nullptr, &err);
                        }
                        else
                        {
                            spore_response_t resp{};
                            resp.response.setRaw(rawLine);
                            resp.response.setCommand(spore_message_get_capability(msg)
                                                         ? spore_message_get_capability(msg)
                                                         : "");
                            resp.response.setHandle(
                                spore_message_get_handle(msg) ? spore_message_get_handle(msg) : "");
                            size_t na = 0;
                            const spore_arg_t* args = spore_message_get_args(msg, &na);
                            for (size_t i = 0; i < na; ++i)
                                resp.response.addArg(args[i].pKey, args[i].pValue);
                            for (size_t i = 0; i < nf; ++i) resp.response.addFlag(flags[i]);
                            for (auto* h : responseHandlers) h->onResponse(self, &resp, nullptr);
                        }
                        break;
                    }
                    case SPORE_PARSER_TYPE_WITNESS:
                    {
                        spore_witness_t wit{};
                        wit.witness.setRaw(rawLine);
                        size_t na = 0;
                        const spore_arg_t* args = spore_message_get_args(msg, &na);
                        for (size_t i = 0; i < na; ++i)
                        {
                            if (std::string_view(args[i].pKey) == "body")
                                wit.witness.setBody(args[i].pValue);
                            else
                                wit.witness.addArg(args[i].pKey, args[i].pValue);
                        }
                        size_t nf = 0;
                        const char** flags = spore_message_get_flags(msg, &nf);
                        for (size_t i = 0; i < nf; ++i) wit.witness.addFlag(flags[i]);
                        for (auto* h : witnessHandlers) h->onWitness(self, &wit);
                        break;
                    }
                    case SPORE_PARSER_TYPE_PUBLISH:
                    {
                        spore_publish_t pub{};
                        pub.publish.setRaw(rawLine);
                        if (const char* cap = spore_message_get_capability(msg))
                            pub.publish.setTopic(cap);
                        size_t na = 0;
                        const spore_arg_t* args = spore_message_get_args(msg, &na);
                        for (size_t i = 0; i < na; ++i)
                            pub.publish.addArg(args[i].pKey, args[i].pValue);
                        size_t nf = 0;
                        const char** flags = spore_message_get_flags(msg, &nf);
                        for (size_t i = 0; i < nf; ++i) pub.publish.addFlag(flags[i]);
                        for (auto* h : publishHandlers) h->onPublish(self, &pub);
                        break;
                    }
                    default:
                        break;
                }
            };
        }

        spore_message_destroy(msg);
        spore_parser_destroy(parser);
        {
            std::lock_guard<std::mutex> lk(connectionMu);
            if (connection == conn)
            {
                connection.reset();
                connected = false;
            }
        }
        conn->shutdown();
        readyThread.join();
    }

    bool Client::sendAndWait(const spore_request_t* hRequest, int timeoutMs)
    {
        hRequest->request.setResponse("");
        Waiter w;
        std::string handle(hRequest->request.getHandle());
        {
            std::lock_guard<std::mutex> lk(waitMu);
            waiters[handle] = &w;
        }

        send(hRequest);
        std::unique_lock<std::mutex> lk(waitMu);
        if (hasError())
        {
            waiters.erase(handle);
            return false;
        }

        if (!w.cv.wait_for(lk, std::chrono::milliseconds(timeoutMs), [&] { return w.done; }))
        {
            waiters.erase(handle);
            return false;
        }

        hRequest->request.setResponse(std::move(w.raw));
        return true;
    }

    void Client::sendRaw(const char* data, size_t len)
    {
        errorCode.clear();
        errorWhat.clear();
        if (!connected)
        {
            error("NotConnected", "client is not connected");
            return;
        }
        writeRaw(data, len);
    }

}  // namespace spore
