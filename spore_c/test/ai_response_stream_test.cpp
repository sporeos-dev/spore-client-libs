// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "spore_c.h"
#include <gtest/gtest.h>
#include <string>
#include <string_view>

namespace
{
    spore_string_view_t v(std::string_view s)
    {
        return {s.data(), s.size()};
    }

    spore_stream_result_t open(spore_client_t* client, spore_request_t* request,
                               std::initializer_list<spore_string_view_t> fields,
                               spore_stream_t** out)
    {
        return spore_stream_open(client, request, fields.begin(), fields.size(), out);
    }
}

TEST(ResponseStreamInput, ReportsInvalidAndDisconnected)
{
    auto* client = spore_client_create("test.stream");
    auto* req = spore_request_create();
    spore_request_set_handle(req, "h");
    spore_request_set_command(req, "alias.run");
    spore_stream_t* stream = nullptr;
    EXPECT_EQ(open(client, req, {v("bad field")}, &stream),
              SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(stream, nullptr);
    EXPECT_EQ(open(client, req, {v("output")}, &stream),
              SPORE_STREAM_NOT_CONNECTED);
    EXPECT_EQ(stream, nullptr);
    spore_request_destroy(req);
    spore_client_destroy(client);
}

TEST(ResponseStreamInput, ValidatesOpeningMetadataBeforeSending)
{
    auto* client = spore_client_create("test.stream");
    const spore_stream_option_t field{SPORE_STREAM_OPTION_FIELD, v("output"), {}};
    auto openWith = [&](spore_stream_option_t option) {
        const spore_stream_option_t options[]{option, field};
        spore_stream_t* stream = nullptr;
        auto result = spore_stream_open_with_options(client, v("h"), v("alias.run"),
                                                     options, 2, &stream);
        EXPECT_EQ(stream, nullptr);
        return result;
    };
    EXPECT_EQ(openWith({SPORE_STREAM_OPTION_ARG, v("output"), v("already set")}),
              SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(openWith({SPORE_STREAM_OPTION_FLAG, v("ok"), {}}), SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(openWith({SPORE_STREAM_OPTION_ARG, v("note"), v(std::string_view("a\0b", 3))}),
              SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(openWith({SPORE_STREAM_OPTION_FLAG, v("verbose"), {}}), SPORE_STREAM_NOT_CONNECTED);
    spore_client_destroy(client);
}

#if !defined(_WIN32)
#include <sys/socket.h>
#include <unistd.h>
#define private public
#include "defs.h"
#undef private

namespace
{
    class ResponseStreamSocket : public ::testing::Test
    {
    protected:
        spore_client_t* client = nullptr;
        spore_request_t* req = nullptr;
        int peer = -1;

        void SetUp() override
        {
            int fds[2];
            ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, fds), 0);
            client = spore_client_create("test.stream");
            client->client.connection = std::make_shared<spore::Client::Connection>();
            client->client.connection->fd = fds[0];
            client->client.connected = true;
            peer = fds[1];
            req = spore_request_create();
            spore_request_set_handle(req, "h");
            spore_request_set_command(req, "alias.run");
        }

        void TearDown() override
        {
            spore_request_destroy(req);
            spore_client_destroy(client);
            if (peer >= 0)
                close(peer);
        }

        std::string readLine()
        {
            std::string line;
            char c;
            while (read(peer, &c, 1) == 1 && c != '\n')
                line += c;
            return line;
        }
    };
}

TEST_F(ResponseStreamSocket, CompletesOnceAndCopiesRequest)
{
    spore_stream_t* stream = nullptr;
    ASSERT_EQ(open(client, req, {v("output")}, &stream), SPORE_STREAM_OK);
    spore_request_destroy(req);
    req = nullptr;
    EXPECT_EQ(spore_stream_chunk(stream, v("output"), v("  \"<<\" >> \\n\r\n\t ")), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_close(stream, v("output")), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_complete(stream), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_chunk(stream, v("output"), v("late")), SPORE_STREAM_CLOSED);
    EXPECT_EQ(spore_stream_close(stream, v("output")), SPORE_STREAM_CLOSED);
    EXPECT_EQ(spore_stream_complete(stream), SPORE_STREAM_CLOSED);
    EXPECT_EQ(spore_stream_fail(stream, v("Execution"), v("late")), SPORE_STREAM_CLOSED);
    EXPECT_EQ(readLine(), "~h:alias.run output=<<");
    EXPECT_EQ(readLine(), R"(~h:output<<   "<<" >> \\n\r\n\t )");
    EXPECT_EQ(readLine(), "~h:output>>");
    EXPECT_EQ(readLine(), "~h:alias.run ok");
    spore_stream_destroy(stream);
}

TEST_F(ResponseStreamSocket, AccessorsExposeTheMostRecentlySentChunk)
{
    spore_stream_t* stream = nullptr;
    ASSERT_EQ(open(client, req, {v("output")}, &stream), SPORE_STREAM_OK);
    EXPECT_STREQ(spore_stream_get_handle(stream), "h");

    size_t size = 0;
    ASSERT_NE(spore_stream_get_text(stream, &size), nullptr);
    EXPECT_EQ(size, 0u);
    ASSERT_EQ(spore_stream_chunk(stream, v("output"), v("first\n")), SPORE_STREAM_OK);
    EXPECT_STREQ(spore_stream_get_field(stream), "output");
    const std::string nul("bad\0text", 8);
    EXPECT_EQ(spore_stream_chunk(stream, v("output"), v(nul)), SPORE_STREAM_INVALID_ARGUMENT);
    const char* text = spore_stream_get_text(stream, &size);
    ASSERT_NE(text, nullptr);
    EXPECT_EQ(std::string(text, size), "first\n");
    ASSERT_EQ(spore_stream_close(stream, v("output")), SPORE_STREAM_OK);
    ASSERT_EQ(spore_stream_complete(stream), SPORE_STREAM_OK);
    EXPECT_EQ(readLine(), "~h:alias.run output=<<");
    EXPECT_EQ(readLine(), R"(~h:output<< first\n)");
    EXPECT_EQ(readLine(), "~h:output>>");
    EXPECT_EQ(readLine(), "~h:alias.run ok");
    spore_stream_destroy(stream);
}

TEST_F(ResponseStreamSocket, FailureLeavesUnfinishedFieldOpen)
{
    spore_stream_t* stream = nullptr;
    ASSERT_EQ(open(client, req, {v("output")}, &stream), SPORE_STREAM_OK);
    ASSERT_EQ(spore_stream_chunk(stream, v("output"), v("partial\n")), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_fail(stream, v("Execution"), v("failed\nretry")), SPORE_STREAM_OK);
    EXPECT_EQ(readLine(), "~h:alias.run output=<<");
    EXPECT_EQ(readLine(), R"(~h:output<< partial\n)");
    EXPECT_EQ(readLine(), R"(~h:alias.run error code=Execution what="failed\nretry" node_error)");
    spore_stream_destroy(stream);
}

TEST_F(ResponseStreamSocket, RejectsInvalidInputAndRemainsOpen)
{
    spore_stream_t* stream = nullptr;
    ASSERT_EQ(open(client, req, {v("output")}, &stream), SPORE_STREAM_OK);
    const std::string nul("bad\0text", 8);
    EXPECT_EQ(spore_stream_chunk(stream, v("output"), v(nul)), SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(spore_stream_fail(stream, v("bad code"), v("reason")), SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(spore_stream_fail(stream, v("Execution"), v(nul)), SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(spore_stream_fail(stream, v("Execution"), v("")), SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(spore_stream_close(stream, v("output")), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_complete(stream), SPORE_STREAM_OK);
    EXPECT_EQ(readLine(), "~h:alias.run output=<<");
    EXPECT_EQ(readLine(), "~h:output>>");
    EXPECT_EQ(readLine(), "~h:alias.run ok");
    spore_stream_destroy(stream);
}

TEST_F(ResponseStreamSocket, DisconnectionStopsFurtherOperations)
{
    spore_stream_t* stream = nullptr;
    ASSERT_EQ(open(client, req, {v("output")}, &stream), SPORE_STREAM_OK);
    EXPECT_EQ(readLine(), "~h:alias.run output=<<");
    spore_client_disconnect(client);
    EXPECT_EQ(spore_stream_chunk(stream, v("output"), v("text")), SPORE_STREAM_NOT_CONNECTED);
    EXPECT_EQ(spore_stream_close(stream, v("output")), SPORE_STREAM_NOT_CONNECTED);
    EXPECT_EQ(spore_stream_fail(stream, v("Execution"), v("reason")), SPORE_STREAM_NOT_CONNECTED);
    spore_stream_destroy(stream);
}

TEST_F(ResponseStreamSocket, SendFailureIsReportedByTheStream)
{
    spore_stream_t* stream = nullptr;
    ASSERT_EQ(open(client, req, {v("output")}, &stream), SPORE_STREAM_OK);
    EXPECT_EQ(readLine(), "~h:alias.run output=<<");
    close(peer);
    peer = -1;
    EXPECT_EQ(spore_stream_chunk(stream, v("output"), v("text")), SPORE_STREAM_SEND_FAILED);
    EXPECT_EQ(spore_stream_close(stream, v("output")), SPORE_STREAM_SEND_FAILED);
    spore_stream_destroy(stream);
}

TEST_F(ResponseStreamSocket, ConcurrentStreamsKeepFramesSeparate)
{
    spore_stream_t* first = nullptr;
    spore_stream_t* second = nullptr;
    ASSERT_EQ(open(client, req, {v("output")}, &first), SPORE_STREAM_OK);
    spore_request_set_handle(req, "other");
    ASSERT_EQ(open(client, req, {v("output")}, &second), SPORE_STREAM_OK);
    std::atomic<bool> failed{false};
    auto write = [&failed](spore_stream_t* stream, const char* text) {
        for (int i = 0; i < 20; ++i)
            if (spore_stream_chunk(stream, v("output"), v(text)) != SPORE_STREAM_OK)
                failed = true;
        if (spore_stream_close(stream, v("output")) != SPORE_STREAM_OK ||
            spore_stream_complete(stream) != SPORE_STREAM_OK)
            failed = true;
    };
    std::thread a(write, first, "first");
    std::thread b(write, second, "second");
    a.join();
    b.join();
    ASSERT_FALSE(failed);
    EXPECT_EQ(readLine(), "~h:alias.run output=<<");
    EXPECT_EQ(readLine(), "~other:alias.run output=<<");
    int firstChunks = 0;
    int secondChunks = 0;
    int completions = 0;
    for (int i = 0; i < 44; ++i)
    {
        auto line = readLine();
        if (line == "~h:output<< first")
            ++firstChunks;
        else if (line == "~other:output<< second")
            ++secondChunks;
        else if (line == "~h:output>>" || line == "~other:output>>" ||
                 line == "~h:alias.run ok" || line == "~other:alias.run ok")
            ++completions;
        else
            ADD_FAILURE() << "unexpected frame: " << line;
    }
    EXPECT_EQ(firstChunks, 20);
    EXPECT_EQ(secondChunks, 20);
    EXPECT_EQ(completions, 4);
    spore_stream_destroy(first);
    spore_stream_destroy(second);
}

TEST_F(ResponseStreamSocket, MultiFieldLifecycle)
{
    spore_stream_t* stream = nullptr;
    ASSERT_EQ(open(client, req, {v("output"), v("log")}, &stream), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_complete(stream), SPORE_STREAM_INVALID_STATE);
    EXPECT_EQ(spore_stream_chunk(stream, v("unknown"), v("message")), SPORE_STREAM_INVALID_STATE);
    EXPECT_EQ(spore_stream_close(stream, v("unknown")), SPORE_STREAM_INVALID_STATE);
    EXPECT_EQ(spore_stream_chunk(stream, v("log"), v("message\n")), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_close(stream, v("log")), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_close(stream, v("log")), SPORE_STREAM_INVALID_STATE);
    EXPECT_EQ(spore_stream_chunk(stream, v("log"), v("late")), SPORE_STREAM_INVALID_STATE);
    EXPECT_EQ(spore_stream_complete(stream), SPORE_STREAM_INVALID_STATE);
    EXPECT_EQ(spore_stream_close(stream, v("output")), SPORE_STREAM_OK);
    EXPECT_EQ(spore_stream_complete(stream), SPORE_STREAM_OK);
    EXPECT_EQ(readLine(), "~h:alias.run output=<< log=<<");
    EXPECT_EQ(readLine(), R"(~h:log<< message\n)");
    EXPECT_EQ(readLine(), "~h:log>>");
    EXPECT_EQ(readLine(), "~h:output>>");
    EXPECT_EQ(readLine(), "~h:alias.run ok");
    spore_stream_destroy(stream);
}

TEST_F(ResponseStreamSocket, RejectsInvalidFieldDeclarations)
{
    spore_stream_t* stream = nullptr;
    for (auto name : {"capture", "cast", "code", "what", "error", "ok", "cancelled",
                      "spore.time", "bad]field", "bad|field", "bad\xc2\xa0" "field"})
        EXPECT_EQ(open(client, req, {v(name)}, &stream), SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(open(client, req, {v("output"), v("output")}, &stream),
              SPORE_STREAM_INVALID_ARGUMENT);
    EXPECT_EQ(open(client, req, {}, &stream), SPORE_STREAM_INVALID_ARGUMENT);
}
#endif
