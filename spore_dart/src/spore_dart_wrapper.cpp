// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "spore_dart_wrapper.h"
#include "spore_c.h"
#include "spore_parser.h"

#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace
{
    char* copyWire(const char* wire)
    {
        if (!wire)
            return nullptr;
        const size_t size = std::strlen(wire) + 1;
        auto* result = static_cast<char*>(std::malloc(size));
        if (result)
            std::memcpy(result, wire, size);
        return result;
    }

    template<typename Frame, typename AddArg, typename AddFlag>
    bool addFields(Frame* frame, AddArg arg, AddFlag flag,
                   const char* const* keys, const char* const* values, size_t argCount,
                   const char* const* flags, size_t flagCount)
    {
        for (size_t i = 0; i < argCount; ++i)
        {
            if constexpr (std::is_same_v<decltype(arg(frame, keys[i], values[i])), bool>)
            {
                if (!arg(frame, keys[i], values[i]))
                    return false;
            }
            else
                arg(frame, keys[i], values[i]);
        }
        for (size_t i = 0; i < flagCount; ++i)
        {
            if constexpr (std::is_same_v<decltype(flag(frame, flags[i])), bool>)
            {
                if (!flag(frame, flags[i]))
                    return false;
            }
            else
                flag(frame, flags[i]);
        }
        return true;
    }

    struct DecodedFields : spore_dart_fields
    {
        DecodedFields() : spore_dart_fields{} {}
        std::unique_ptr<spore_message_t, decltype(&spore_message_destroy)>
            frame{spore_message_create(), spore_message_destroy};
        std::vector<spore_dart_arg> entries;
    };
}

char* spore_dart_request_to_wire(const char* command, const char* handle,
                                const char* const* keys, const char* const* values,
                                size_t arg_count, const char* const* flags, size_t flag_count)
{
    try
    {
        std::unique_ptr<spore_request_t, decltype(&spore_request_destroy)>
            request(spore_request_create(), spore_request_destroy);
        spore_request_set_command(request.get(), command);
        spore_request_set_handle(request.get(), handle);
        for (size_t i = 0; i < arg_count; ++i)
            spore_request_add_arg(request.get(), keys[i], values[i]);
        for (size_t i = 0; i < flag_count; ++i)
            spore_request_add_flag(request.get(), flags[i]);
        spore_request_serialize(request.get());

        return copyWire(spore_request_get_serialized(request.get()));
    }
    catch (const std::bad_alloc&)
    {
        return nullptr;
    }
    catch (const std::length_error&)
    {
        return nullptr;
    }
}

void spore_dart_free_string(char* text)
{
    std::free(text);
}

char* spore_dart_frame_to_wire(spore_dart_event_kind kind, const char* name, const char* handle,
                              const char* code, const char* message,
                              const char* const* keys, const char* const* values, size_t arg_count,
                              const char* const* flags, size_t flag_count)
{
    try
    {
        auto build = [&](auto* frame, auto destroy, auto arg, auto flag, auto serialize, auto wire,
                         auto initialize) {
            std::unique_ptr<std::remove_pointer_t<decltype(frame)>, decltype(destroy)> owner(frame, destroy);
            if (!frame)
                return static_cast<char*>(nullptr);
            initialize(frame);
            if (!addFields(frame, arg, flag, keys, values, arg_count, flags, flag_count))
                return static_cast<char*>(nullptr);
            serialize(frame);
            return copyWire(wire(frame));
        };

        switch (kind)
        {
            case SPORE_DART_RESPONSE:
                return build(spore_response_create(), spore_response_destroy, spore_response_add_arg,
                             spore_response_add_flag, spore_response_serialize, spore_response_get_serialized,
                             [&](auto* frame) {
                                 spore_response_set_command(frame, name);
                                 spore_response_set_handle(frame, handle);
                             });
            case SPORE_DART_REJECTION:
                return build(spore_response_error_create(), spore_response_error_destroy, spore_response_error_add_arg,
                             spore_response_error_add_flag, spore_response_error_serialize,
                             spore_response_error_get_serialized, [&](auto* frame) {
                                 spore_response_error_set_command(frame, name);
                                 spore_response_error_set_handle(frame, handle);
                                 spore_response_error_set_code(frame, code);
                                 spore_response_error_set_what(frame, message);
                             });
            case SPORE_DART_PUBLISH:
                return build(spore_publish_create(), spore_publish_destroy, spore_publish_add_arg,
                             spore_publish_add_flag, spore_publish_serialize, spore_publish_get_serialized,
                             [&](auto* frame) { spore_publish_set_topic(frame, name); });
            case SPORE_DART_WITNESS:
                return build(spore_witness_create(), spore_witness_destroy, spore_witness_add_arg,
                             spore_witness_add_flag, spore_witness_serialize, spore_witness_get_serialized,
                             [&](auto* frame) { spore_witness_set_body(frame, message); });
            case SPORE_DART_WATCH_ATTACH:
            case SPORE_DART_WATCH_DETACH:
            case SPORE_DART_WATCH_EMIT:
            case SPORE_DART_WATCH_END:
            {
                auto* frame = kind == SPORE_DART_WATCH_ATTACH ? spore_watch_attach_create(name, handle) :
                              kind == SPORE_DART_WATCH_DETACH ? spore_watch_detach_create(handle) :
                              kind == SPORE_DART_WATCH_EMIT ? spore_watch_emit_create(handle) :
                              spore_watch_end_create(handle);
                return build(frame, spore_watch_destroy, spore_watch_add_arg, spore_watch_add_flag,
                             spore_watch_serialize, spore_watch_get_serialized, [](auto*) {});
            }
            default:
                return nullptr;
        }
    }
    catch (const std::bad_alloc&)
    {
        return nullptr;
    }
    catch (const std::length_error&)
    {
        return nullptr;
    }
}

const spore_dart_fields* spore_dart_fields_decode(const char* data, size_t size)
{
    try
    {
        std::unique_ptr<spore_parser_t, decltype(&spore_parser_destroy)>
            parser(spore_parser_create(), spore_parser_destroy);
        auto result = std::make_unique<DecodedFields>();
        auto* frame = result->frame.get();
        if (size && data[size - 1] == '\n')
            --size;
        if (size && data[size - 1] == '\r')
            --size;
        spore_parse(parser.get(), data, size, frame);
        if (spore_parser_has_error(parser.get()))
            return nullptr;
        result->name = spore_message_get_capability(frame);
        result->handle = spore_message_get_handle(frame);
        result->stream_text = spore_message_get_stream_text(frame, &result->stream_text_size);
        result->flags = spore_message_get_flags(frame, &result->flag_count);
        const auto* args = spore_message_get_args(frame, &result->arg_count);
        for (size_t i = 0; i < result->arg_count; ++i)
            result->entries.push_back({args[i].pKey, args[i].pValue});
        result->arguments = result->entries.data();
        return result.release();
    }
    catch (const std::bad_alloc&)
    {
        return nullptr;
    }
    catch (const std::length_error&)
    {
        return nullptr;
    }
}

void spore_dart_fields_destroy(const spore_dart_fields* fields)
{
    delete static_cast<const DecodedFields*>(fields);
}
