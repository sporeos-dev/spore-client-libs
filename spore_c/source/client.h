/*
 * Copyright 2026 Matt Harrison
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "spore_c.h"
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <map>

#if defined(_WIN32)
    #include <winsock2.h>
using socket_t = SOCKET;
static constexpr socket_t kInvalidSocket = INVALID_SOCKET;
#else
using socket_t = int;
static constexpr socket_t kInvalidSocket = -1;
#endif

namespace spore
{
    class Client
    {
    public:
        explicit Client(std::string_view nodeId);
        ~Client();

        bool isConnected() const;
        bool hasError() const;
        std::string_view getErrorCode() const;
        std::string_view getErrorWhat() const;

        void connect(const char* path = nullptr);
        void disconnect();

        spore_handler_t* registerRequestHandler(spore_request_fn fn);
        spore_handler_t* registerGuardHandler(spore_request_fn fn);
        spore_handler_t* registerMutateHandler(spore_request_fn fn);
        spore_handler_t* registerResponseHandler(spore_response_fn fn);
        spore_handler_t* registerStreamHandler(spore_stream_fn fn);
        spore_handler_t* registerStreamOpenHandler(spore_stream_fn fn);
        spore_handler_t* registerStreamCloseHandler(spore_stream_fn fn);
        spore_handler_t* registerWatchHandler(spore_watch_kind_t kind, spore_watch_fn fn);
        spore_handler_t* registerWitnessHandler(spore_witness_fn fn);
        spore_handler_t* registerPublishHandler(spore_publish_fn fn);
        spore_handler_t* registerParseErrorHandler(spore_parse_error_fn fn);
        void unregisterHandler(spore_handler_t* hHandler);

        void send(const spore_request_t* hRequest);
        void sendResponse(const spore_response_t* hResponse);
        void sendResponseError(const spore_response_error_t* hError);
        void sendWitness(const spore_witness_t* hWitness);
        void sendPublish(const spore_publish_t* hPublish);

        void setReadyHandler(spore_ready_fn fn);

        void listen();
        // needs listen() running on another thread, so not callable from a handler
        bool sendAndWait(const spore_request_t* hRequest, int timeoutMs = 5000);
        void sendRaw(const char* data, size_t len);
        spore_stream_result_t sendRawChecked(const char* data, size_t len);

        spore_client_t* self = nullptr;  // back-pointer set by spore_client_create

    private:
        struct Connection
        {
            ~Connection();
            void shutdown();

            socket_t fd = kInvalidSocket;
            std::mutex writeMu;
            bool listening = false;  // Protected by connectionMu.
        };

        void clearError();
        void error(std::string_view code, std::string_view what);
        bool handshake(socket_t fd);
        static spore_stream_result_t sendOn(Connection& conn, const char* data, size_t len);
        void writeRaw(const char* data, size_t len);  // mutex-protected socket write
        static std::string defaultSocketPath();

        std::string nodeId;
        std::mutex connectionMu;
        std::shared_ptr<Connection> connection;
        std::atomic<bool> connected{ false };
        std::atomic<int> nextId{ 0 };
        mutable std::mutex errorMu;
        std::string errorCode;
        std::string errorWhat;

        spore_ready_fn readyFn = nullptr;

        struct Waiter
        {
            std::condition_variable cv;
            std::string raw;
            bool done = false;
        };
        std::mutex waitMu;
        std::map<std::string, Waiter*> waiters;  // handle -> waiter

        std::vector<spore_handler_t*> requestHandlers;
        std::mutex guardHandlersMu;
        std::vector<spore_handler_t*> guardHandlers;
        std::mutex mutateHandlersMu;
        std::vector<spore_handler_t*> mutateHandlers;
        std::vector<spore_handler_t*> responseHandlers;
        std::mutex streamHandlersMu;
        std::vector<spore_handler_t*> streamHandlers;
        std::vector<spore_handler_t*> streamOpenHandlers;
        std::vector<spore_handler_t*> streamCloseHandlers;
        std::mutex watchHandlersMu;
        std::vector<spore_handler_t*> watchHandlers;
        std::vector<spore_handler_t*> witnessHandlers;
        std::vector<spore_handler_t*> publishHandlers;
        std::vector<spore_handler_t*> parseErrorHandlers;
    };

}  // namespace spore
