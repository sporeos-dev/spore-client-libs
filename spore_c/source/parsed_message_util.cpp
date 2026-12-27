// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "parsed_message_util.h"
#include "message.h"
#include "spore_parser.h"

namespace spore
{
    void populateMessage(Message& msg, spore_message_t* parsed, bool skipErrorFields)
    {
        const char* capability = spore_message_get_capability(parsed);
        const char* handle = spore_message_get_handle(parsed);
        msg.setCommand(capability ? capability : "");
        msg.setHandle(handle ? handle : "");
        size_t nArgs = 0;
        const spore_arg_t* args = spore_message_get_args(parsed, &nArgs);
        for (size_t i = 0; i < nArgs; ++i)
        {
            std::string_view key(args[i].pKey);
            if (!skipErrorFields || (key != "code" && key != "what"))
                msg.addArg(key, args[i].pValue);
        }
        size_t nFlags = 0;
        const char** flags = spore_message_get_flags(parsed, &nFlags);
        for (size_t i = 0; i < nFlags; ++i) msg.addFlag(flags[i]);
    }
}  // namespace spore
