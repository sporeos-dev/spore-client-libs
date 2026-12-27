// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "watch.h"

namespace spore
{
    Watch::Watch(spore_watch_kind_t kind) : kind(kind)
    {
    }

    spore_watch_kind_t Watch::getKind() const
    {
        return kind;
    }

    void Watch::serialize()
    {
        serialized = toWire();
    }

    std::string Watch::toWire() const
    {
        std::string s;
        switch (kind)
        {
            case SPORE_WATCH_ATTACH: s = "watch attach " + command; break;
            case SPORE_WATCH_DETACH: s = "watch detach"; break;
            case SPORE_WATCH_EMIT:   s = "watch emit"; break;
            case SPORE_WATCH_END:    s = "watch end"; break;
            default: return {};
        }

        if (kind != SPORE_WATCH_ATTACH)
            s += " ~" + handle;
        for (const auto& [key, value] : args)
        {
            // Unquoted opening brackets can consume the watch handle or following fields.
            if (value.find_first_of("[{") != std::string::npos)
                s += " " + key + "=" + quote(value);
            else
                serializeArg(s, key, value);
        }
        for (const auto& flag : flags) s += " " + flag;
        if (kind == SPORE_WATCH_ATTACH)
            s += " ~" + handle;
        s += "\n";
        return s;
    }

}  // namespace spore
