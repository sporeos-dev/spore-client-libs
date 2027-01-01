/*
 * Copyright 2026 Matt Harrison
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "message.h"
#include "spore_c.h"

namespace spore
{
    class Watch : public Message
    {
    public:
        explicit Watch(spore_watch_kind_t kind);
        spore_watch_kind_t getKind() const;
        void serialize();
        std::string toWire() const;

    private:
        spore_watch_kind_t kind;
    };

}  // namespace spore
