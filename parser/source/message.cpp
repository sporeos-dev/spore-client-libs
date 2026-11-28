// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0


#include "message.h"
#include "spore_parser.h"

namespace spore
{
    std::string_view message::getCapability() const
    {
        return capability;
    }

    std::string_view message::getHandle() const
    {
        return handle;
    }

    std::string_view message::getStreamField() const
    {
        return streamField;
    }

    std::string_view message::getStreamText() const
    {
        return streamText;
    }

    std::vector<const char*>& message::getStreamFields()
    {
        streamFieldsC.clear();
        for (const auto& field : streamFields) streamFieldsC.push_back(field.c_str());
        return streamFieldsC;
    }

    std::vector<spore_arg_t>& message::getArgs()
    {
        argsC.clear();
        for (const auto& a : args) argsC.push_back({ a.first.c_str(), a.second.c_str() });
        return argsC;
    }

    std::vector<const char*>& message::getFlags()
    {
        flagsC.clear();
        for (const auto& f : flags) flagsC.push_back(f.c_str());
        return flagsC;
    }

    void message::setCapability(std::string_view cap)
    {
        capability = cap;
    }

    void message::setHandle(std::string_view h)
    {
        handle = h;
    }

    void message::setStreamField(std::string_view field)
    {
        streamField = field;
    }

    void message::setStreamText(std::string_view text)
    {
        streamText = text;
    }

    void message::addStreamField(std::string_view field)
    {
        streamFields.emplace_back(field);
    }

    void message::clearStreamFields()
    {
        streamFields.clear();
        streamFieldsC.clear();
    }

    void message::addArg(std::string_view key, std::string_view value)
    {
        args.emplace_back(key, value);
    }

    void message::addFlag(std::string_view flag)
    {
        flags.emplace_back(flag);
    }
}  // namespace spore