/*
 * Copyright 2026 Matt Harrison
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

struct spore_message_t;

namespace spore
{
    class Message;

    void populateMessage(Message& msg, spore_message_t* parsed, bool skipErrorFields = false);
}  // namespace spore
