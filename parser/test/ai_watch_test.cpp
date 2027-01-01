// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "fixture.h"

class Watch : public Fixture {};

TEST_F(Watch, ParsesCallerEndedWatch)
{
    parse(R"(watch attach filesystem.changes path="/notes" ~h1)");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_WATCH_ATTACH);
    EXPECT_STREQ(spore_message_get_capability(message), "filesystem.changes");
    EXPECT_STREQ(spore_message_get_handle(message), "h1");
    EXPECT_EQ(arg("path"), "/notes");
    EXPECT_TRUE(flags.empty());

    parse("~h1:filesystem.changes ok capture=com.example.filesystem");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_RESPONSE);
    EXPECT_STREQ(spore_message_get_handle(message), "h1");
    EXPECT_STREQ(spore_message_get_capability(message), "filesystem.changes");
    EXPECT_EQ(arg("capture"), "com.example.filesystem");
    EXPECT_TRUE(flag("ok"));
    EXPECT_EQ(args.size(), 1u);

    parse(R"(watch emit ~h1 path="/notes/today.md" change=modified)");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_WATCH_EMIT);
    EXPECT_STREQ(spore_message_get_handle(message), "h1");
    EXPECT_EQ(spore_message_get_capability(message), nullptr);
    EXPECT_EQ(arg("path"), "/notes/today.md");
    EXPECT_EQ(arg("change"), "modified");
    EXPECT_EQ(args.size(), 2u);
    EXPECT_TRUE(flags.empty());

    parse("watch detach ~h1");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_WATCH_DETACH);
    EXPECT_STREQ(spore_message_get_handle(message), "h1");
    EXPECT_TRUE(args.empty());
    EXPECT_TRUE(flags.empty());

    parse("watch end ~h1 detached");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_WATCH_END);
    EXPECT_STREQ(spore_message_get_handle(message), "h1");
    EXPECT_EQ(flags, (std::vector<std::string>{"detached"}));
}

TEST_F(Watch, ParsesProviderEndedWatchAndOptionalFinalEvent)
{
    parse(R"(watch attach clock.alarm at="08:00" ~h2)");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_WATCH_ATTACH);
    EXPECT_STREQ(spore_message_get_handle(message), "h2");
    EXPECT_STREQ(spore_message_get_capability(message), "clock.alarm");
    EXPECT_EQ(arg("at"), "08:00");

    parse("~h2:clock.alarm ok capture=com.example.clock");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_RESPONSE);

    parse("watch end ~h2 fired");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_WATCH_END);
    EXPECT_STREQ(spore_message_get_handle(message), "h2");
    EXPECT_EQ(flags, (std::vector<std::string>{"fired"}));

    parse(R"(watch end ~next fired label="morning alarm")");
    validate();
    ASSERT_FALSE(spore_parser_has_error(parser));
    EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_WATCH_END);
    EXPECT_STREQ(spore_message_get_handle(message), "next");
    EXPECT_EQ(arg("label"), "morning alarm");
}

TEST_F(Watch, RejectsMalformedWatchHeaders)
{
    const struct
    {
        const char* raw;
        spore_parser_type_t type;
    } cases[] = {
        {"watch attach ~h", SPORE_PARSER_TYPE_WATCH_ATTACH},
        {"watch attach path=/notes ~h", SPORE_PARSER_TYPE_WATCH_ATTACH},
        {"watch attach filesystem.changes", SPORE_PARSER_TYPE_WATCH_ATTACH},
        {"watch attach filesystem.changes ~first ~last", SPORE_PARSER_TYPE_WATCH_ATTACH},
        {"watch emit path=/notes ~h", SPORE_PARSER_TYPE_WATCH_EMIT},
        {"watch emit ~h:filesystem.changes", SPORE_PARSER_TYPE_WATCH_EMIT},
        {"watch detach ~h extra", SPORE_PARSER_TYPE_WATCH_DETACH},
        {"watch end ~ fired", SPORE_PARSER_TYPE_WATCH_END},
    };
    for (const auto& test : cases)
    {
        SCOPED_TRACE(test.raw);
        parse(test.raw);
        validate();
        EXPECT_EQ(spore_parser_get_type(parser), test.type);
        EXPECT_STREQ(spore_parser_get_error_code(parser), "Malformed");
    }
}

TEST_F(Watch, LeavesOtherWatchPrefixedRequestsUnchanged)
{
    for (const std::string raw : {"watch status ~h", R"(watch "attach" ~h)"})
    {
        SCOPED_TRACE(raw);
        parse(raw);
        validate();
        EXPECT_FALSE(spore_parser_has_error(parser));
        EXPECT_EQ(spore_parser_get_type(parser), SPORE_PARSER_TYPE_REQUEST);
        EXPECT_STREQ(spore_message_get_capability(message), "watch");
        EXPECT_STREQ(spore_message_get_handle(message), "h");
    }
}
