// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "spore_c.h"
#include <gtest/gtest.h>
#include <memory>

namespace
{
    using WatchPtr = std::unique_ptr<spore_watch_t, decltype(&spore_watch_destroy)>;
}

TEST(WatchBuilders, RejectsInvalidInputAndReportsDisconnectedSends)
{
    EXPECT_EQ(spore_watch_attach_create("bad capability", "h"), nullptr);
    EXPECT_EQ(spore_watch_emit_create("h\nwatch end ~other"), nullptr);
    WatchPtr detach(spore_watch_detach_create("h"), spore_watch_destroy);
    WatchPtr emit(spore_watch_emit_create("h"), spore_watch_destroy);
    ASSERT_NE(detach, nullptr);
    ASSERT_NE(emit, nullptr);
    EXPECT_FALSE(spore_watch_add_arg(detach.get(), "path", "/notes"));
    EXPECT_FALSE(spore_watch_add_flag(detach.get(), "detached"));
    EXPECT_FALSE(spore_watch_add_arg(emit.get(), "key=value", "extra"));
    EXPECT_FALSE(spore_watch_add_flag(emit.get(), "~other"));

    std::unique_ptr<spore_client_t, decltype(&spore_client_destroy)> client(
        spore_client_create("test.watch"), spore_client_destroy);
    EXPECT_EQ(spore_watch_accept(client.get(), detach.get()), SPORE_WATCH_INVALID_ARGUMENT);
    EXPECT_EQ(spore_watch_send(client.get(), nullptr), SPORE_WATCH_INVALID_ARGUMENT);
    EXPECT_EQ(spore_watch_send(client.get(), emit.get()), SPORE_WATCH_NOT_CONNECTED);
}

#if !defined(_WIN32)

#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

#define private public
#include "defs.h"
#undef private

namespace
{
    std::vector<std::string> watchEvents;

    void onWatchAttach(spore_client_t* client, const spore_watch_t* attach)
    {
        EXPECT_EQ(spore_watch_get_kind(attach), SPORE_WATCH_ATTACH);
        const char* handle = spore_watch_get_handle(attach);
        const char* capability = spore_watch_get_capability(attach);
        ASSERT_NE(handle, nullptr);
        ASSERT_NE(capability, nullptr);
        watchEvents.push_back(std::string("attach:") + handle);

        if (spore_watch_has_flag(attach, "deny"))
        {
            EXPECT_EQ(spore_watch_reject(client, attach, "Denied\nwatch end ~h1", "bad code"),
                      SPORE_WATCH_INVALID_ARGUMENT);
            EXPECT_EQ(spore_watch_reject(client, attach, "Denied", "watch not allowed"),
                      SPORE_WATCH_OK);
            return;
        }

        EXPECT_EQ(spore_watch_accept(client, attach), SPORE_WATCH_OK);
        if (std::string_view(capability) == "clock.alarm")
        {
            EXPECT_STREQ(spore_watch_get_arg(attach, "at"), "08:00");
            WatchPtr end(spore_watch_end_create(handle), spore_watch_destroy);
            ASSERT_TRUE(spore_watch_add_flag(end.get(), "fired"));
            EXPECT_EQ(spore_watch_send(client, end.get()), SPORE_WATCH_OK);
        }
        else
        {
            EXPECT_STREQ(capability, "filesystem.changes");
            EXPECT_STREQ(spore_watch_get_arg(attach, "path"), "/notes");
            WatchPtr emit(spore_watch_emit_create(handle), spore_watch_destroy);
            ASSERT_TRUE(spore_watch_add_arg(emit.get(), "path", "/notes/[today.md"));
            ASSERT_TRUE(spore_watch_add_arg(emit.get(), "change", "modified"));
            EXPECT_EQ(spore_watch_send(client, emit.get()), SPORE_WATCH_OK);
        }
    }

    void onWatchDetach(spore_client_t* client, const spore_watch_t* detach)
    {
        EXPECT_EQ(spore_watch_get_kind(detach), SPORE_WATCH_DETACH);
        const char* handle = spore_watch_get_handle(detach);
        ASSERT_NE(handle, nullptr);
        watchEvents.push_back(std::string("detach:") + handle);
        WatchPtr end(spore_watch_end_create(handle), spore_watch_destroy);
        ASSERT_TRUE(spore_watch_add_flag(end.get(), "detached"));
        EXPECT_EQ(spore_watch_send(client, end.get()), SPORE_WATCH_OK);
    }

    void onWatchEmit(spore_client_t*, const spore_watch_t* emit)
    {
        watchEvents.emplace_back("emit");
        EXPECT_EQ(spore_watch_get_kind(emit), SPORE_WATCH_EMIT);
        EXPECT_STREQ(spore_watch_get_handle(emit), "h1");
        EXPECT_EQ(spore_watch_get_capability(emit), nullptr);
        EXPECT_STREQ(spore_watch_get_arg(emit, "path"), "/notes/today.md");
        EXPECT_STREQ(spore_watch_get_arg(emit, "change"), "modified");
        EXPECT_STREQ(spore_watch_get_arg(emit, "empty"), "");
        EXPECT_EQ(spore_watch_get_arg(emit, "missing"), nullptr);
        const char* keys[3] = {};
        EXPECT_EQ(spore_watch_get_arg_ids(emit, keys, 3), 3u);
        EXPECT_STREQ(keys[0], "change");
        size_t size = 0;
        const auto* raw = spore_watch_get_raw(emit, &size);
        ASSERT_NE(raw, nullptr);
        EXPECT_EQ(std::string_view(raw, size),
                  "watch emit ~h1 path=\"/notes/today.md\" change=modified empty=\"\"\n");
    }

    void onWatchEnd(spore_client_t*, const spore_watch_t* end)
    {
        EXPECT_EQ(spore_watch_get_kind(end), SPORE_WATCH_END);
        const char* handle = spore_watch_get_handle(end);
        ASSERT_NE(handle, nullptr);
        watchEvents.push_back(std::string("end:") + handle);
        const char* flags[1] = {};
        EXPECT_EQ(spore_watch_get_flags(end, flags, 1), 1u);
        if (std::string_view(handle) == "h1")
            EXPECT_STREQ(flags[0], "detached");
        else
        {
            EXPECT_STREQ(flags[0], "fired");
            EXPECT_STREQ(spore_watch_get_arg(end, "label"), "morning alarm");
        }
    }

    void onWatchResponse(spore_client_t*, const spore_response_t* response,
                         const spore_response_error_t* error)
    {
        if (error)
        {
            EXPECT_STREQ(spore_response_error_get_code(error), "Denied");
            watchEvents.emplace_back("rejected");
            return;
        }
        ASSERT_NE(response, nullptr);
        EXPECT_TRUE(spore_response_has_flag(response, "ok"));
        const char* handle = spore_response_get_handle(response);
        ASSERT_NE(handle, nullptr);
        watchEvents.push_back(std::string("ok:") + handle);
    }

    void onWatchParseError(spore_client_t*, const char* code, const char*, const char*)
    {
        EXPECT_STREQ(code, "Malformed");
        watchEvents.emplace_back("malformed");
    }

    void unexpectedWatch(spore_client_t*, const spore_watch_t*)
    {
        ADD_FAILURE() << "Unregistered watch handler fired";
    }

    class WatchSocket : public ::testing::Test
    {
    protected:
        spore_client_t* client = nullptr;
        int peer = -1;
        std::thread reader;

        void SetUp() override
        {
            watchEvents.clear();
            int fds[2];
            ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, fds), 0);
            client = spore_client_create("test.watch");
            client->client.connection = std::make_shared<spore::Client::Connection>();
            client->client.connection->fd = fds[0];
            client->client.connected = true;
            peer = fds[1];
        }

        void TearDown() override
        {
            if (peer >= 0)
                close(peer);
            if (reader.joinable())
                reader.join();
            spore_client_destroy(client);
        }

        void send(const std::string& data)
        {
            ASSERT_EQ(write(peer, data.data(), data.size()), static_cast<ssize_t>(data.size()));
        }

        std::string readLine()
        {
            std::string line;
            pollfd socket{peer, POLLIN, 0};
            char c;
            while (poll(&socket, 1, 2000) == 1 && read(peer, &c, 1) == 1 && c != '\n')
                line += c;
            return line;
        }

        void listen()
        {
            reader = std::thread([&] { spore_client_listen(client); });
            EXPECT_EQ(readLine(), "READY");
        }

        void finish()
        {
            ASSERT_EQ(shutdown(peer, SHUT_WR), 0);
            reader.join();
        }
    };
}

TEST_F(WatchSocket, CallerSendsAttachAndDetachAndReceivesEvents)
{
    ASSERT_NE(spore_client_register_watch_emit_handler(client, onWatchEmit), nullptr);
    ASSERT_NE(spore_client_register_watch_end_handler(client, onWatchEnd), nullptr);
    ASSERT_NE(spore_client_register_response_handler(client, onWatchResponse), nullptr);
    ASSERT_NE(spore_client_register_parse_error_handler(client, onWatchParseError), nullptr);
    listen();

    WatchPtr attach(spore_watch_attach_create("filesystem.changes", "h1"), spore_watch_destroy);
    ASSERT_TRUE(spore_watch_add_arg(attach.get(), "path", "/notes"));
    spore_watch_serialize(attach.get());
    EXPECT_STREQ(spore_watch_get_serialized(attach.get()), "watch attach filesystem.changes path=/notes ~h1\n");
    EXPECT_EQ(spore_watch_send(client, attach.get()), SPORE_WATCH_OK);
    EXPECT_EQ(readLine(), "watch attach filesystem.changes path=/notes ~h1");
    send("~h1:filesystem.changes ok capture=com.example.filesystem\n"
         "watch emit ~h1 path=\"/notes/today.md\" change=modified empty=\"\"\n"
         "watch emit ~h1 ~other\n");

    WatchPtr detach(spore_watch_detach_create("h1"), spore_watch_destroy);
    EXPECT_EQ(spore_watch_send(client, detach.get()), SPORE_WATCH_OK);
    EXPECT_EQ(readLine(), "watch detach ~h1");
    send("watch end ~h1 detached\n"
         "~h2:clock.alarm ok capture=com.example.clock\n"
         "watch end ~h2 fired label=\"morning alarm\"\n"
         "~h3:clock.alarm error code=Denied what=\"watch not allowed\"\n");
    finish();

    EXPECT_EQ(watchEvents, (std::vector<std::string>{
        "ok:h1", "emit", "malformed", "end:h1", "ok:h2", "end:h2", "rejected"}));
}

TEST_F(WatchSocket, ProviderRepliesAndSendsCallerAndProviderEndedWatches)
{
    ASSERT_NE(spore_client_register_watch_attach_handler(client, onWatchAttach), nullptr);
    ASSERT_NE(spore_client_register_watch_detach_handler(client, onWatchDetach), nullptr);
    auto* removed = spore_client_register_watch_detach_handler(client, unexpectedWatch);
    ASSERT_NE(removed, nullptr);
    spore_client_unregister_handler(client, removed);
    listen();

    send("watch attach filesystem.changes path=\"/notes\" ~h1\n");
    EXPECT_EQ(readLine(), "~h1:filesystem.changes ok");
    EXPECT_EQ(readLine(), "watch emit ~h1 change=modified path=\"/notes/[today.md\"");
    send("watch detach ~h1\n");
    EXPECT_EQ(readLine(), "watch end ~h1 detached");
    send("watch attach clock.alarm at=\"08:00\" ~h2\n");
    EXPECT_EQ(readLine(), "~h2:clock.alarm ok");
    EXPECT_EQ(readLine(), "watch end ~h2 fired");
    send("watch attach clock.alarm deny ~h3\n");
    EXPECT_EQ(readLine(), "~h3:clock.alarm error code=Denied what=\"watch not allowed\" node_error");
    finish();

    EXPECT_EQ(watchEvents, (std::vector<std::string>{"attach:h1", "detach:h1", "attach:h2", "attach:h3"}));
}

#endif
