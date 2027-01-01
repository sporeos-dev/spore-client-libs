/*
 * Copyright 2027 Matt Harrison
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPORE_DART_WRAPPER_H
#define SPORE_DART_WRAPPER_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#define SPORE_DART_EXPORT __declspec(dllexport)
#else
#define SPORE_DART_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    // All strings are UTF-8. Arrays with a nonzero count must contain valid strings.
    // Returns an owned string, or NULL on failure.
    SPORE_DART_EXPORT char* spore_dart_request_to_wire(const char* command,
                                                     const char* handle,
                                                     const char* const* keys,
                                                     const char* const* values,
                                                     size_t arg_count,
                                                     const char* const* flags,
                                                     size_t flag_count);
    SPORE_DART_EXPORT void spore_dart_free_string(char* text);

    typedef struct spore_dart_client spore_dart_client;
    typedef uint32_t spore_dart_event_kind;
    enum
    {
        SPORE_DART_SETUP,
        SPORE_DART_CLOSED,
        SPORE_DART_FAILURE,
        SPORE_DART_REQUEST,
        SPORE_DART_RESPONSE,
        SPORE_DART_REJECTION,
        SPORE_DART_GUARD,
        SPORE_DART_MUTATE,
        SPORE_DART_PUBLISH,
        SPORE_DART_WITNESS,
        SPORE_DART_WATCH_ATTACH,
        SPORE_DART_WATCH_DETACH,
        SPORE_DART_WATCH_EMIT,
        SPORE_DART_WATCH_END,
        SPORE_DART_STREAM_OPEN,
        SPORE_DART_STREAM_CHUNK,
        SPORE_DART_STREAM_CLOSE,
        SPORE_DART_PARSE_ERROR
    };

    // The receiver owns text. CLOSED is the final event, with no text.
    typedef void (*spore_dart_event_fn)(spore_dart_event_kind kind, char* text, size_t size);
    SPORE_DART_EXPORT spore_dart_client* spore_dart_client_start(const char* node_id,
                                                               const char* socket_path,
                                                               spore_dart_event_fn emit);
    SPORE_DART_EXPORT void spore_dart_client_ready(spore_dart_client* client);
    SPORE_DART_EXPORT void spore_dart_client_stop(spore_dart_client* client);
    // Call only after CLOSED and after all outstanding send calls complete.
    SPORE_DART_EXPORT void spore_dart_client_destroy(spore_dart_client* client);
    // Returns an owned error string, or NULL on success.
    SPORE_DART_EXPORT char* spore_dart_client_send(spore_dart_client* client,
                                                   const char* data, size_t size);

    // Serialize a response, rejection, publish, witness, or watch frame.
    // Returns an owned string or NULL if the frame could not be built.
    SPORE_DART_EXPORT char* spore_dart_frame_to_wire(spore_dart_event_kind kind,
                                                   const char* name, const char* handle,
                                                   const char* code, const char* message,
                                                   const char* const* keys,
                                                   const char* const* values, size_t arg_count,
                                                   const char* const* flags, size_t flag_count);

    typedef struct
    {
        const char* key;
        const char* value;
    } spore_dart_arg;

    typedef struct
    {
        const char* name;
        const char* handle;
        const char* stream_text;
        size_t stream_text_size;
        const spore_dart_arg* arguments;
        size_t arg_count;
        const char* const* flags;
        size_t flag_count;
    } spore_dart_fields;

    // The frame and all borrowed views live until fields_destroy.
    SPORE_DART_EXPORT const spore_dart_fields* spore_dart_fields_decode(const char* data, size_t size);
    SPORE_DART_EXPORT void spore_dart_fields_destroy(const spore_dart_fields* fields);

    enum
    {
        SPORE_DART_STREAM_WRITE_CHUNK,
        SPORE_DART_STREAM_WRITE_CLOSE,
        SPORE_DART_STREAM_WRITE_COMPLETE,
        SPORE_DART_STREAM_WRITE_FAIL,
        SPORE_DART_STREAM_WRITE_ABANDON
    };
    SPORE_DART_EXPORT char* spore_dart_writer_open(spore_dart_client* client,
                                                   const char* name, const char* handle,
                                                   const char* const* fields, size_t field_count,
                                                   const char* const* keys,
                                                   const char* const* values, size_t arg_count,
                                                   const char* const* flags, size_t flag_count,
                                                   uint64_t* writer);
    SPORE_DART_EXPORT char* spore_dart_writer_update(spore_dart_client* client, uint64_t writer,
                                                     uint32_t operation, const char* field,
                                                     const char* text, const char* code);

#ifdef __cplusplus
}
#endif

#endif
