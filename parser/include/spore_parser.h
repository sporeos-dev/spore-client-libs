/*
 * Copyright 2026 Matt Harrison
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPORE_PARSER_H
#define SPORE_PARSER_H

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

    // types
    typedef enum
    {
        SPORE_PARSER_TYPE_UNKNOWN,
        SPORE_PARSER_TYPE_REQUEST,
        SPORE_PARSER_TYPE_RESPONSE,
        SPORE_PARSER_TYPE_WITNESS,
        SPORE_PARSER_TYPE_PUBLISH,
        SPORE_PARSER_TYPE_STREAM,
        SPORE_PARSER_TYPE_STREAM_OPEN,
        SPORE_PARSER_TYPE_STREAM_CLOSE,
        SPORE_PARSER_TYPE_WATCH_ATTACH,
        SPORE_PARSER_TYPE_WATCH_EMIT,
        SPORE_PARSER_TYPE_WATCH_DETACH,
        SPORE_PARSER_TYPE_WATCH_END,
        SPORE_PARSER_TYPE_GUARD_CHECK,
        SPORE_PARSER_TYPE_MUTATE,
    } spore_parser_type_t;

    typedef struct spore_parser_t spore_parser_t;
    typedef struct spore_message_t spore_message_t;
    typedef struct
    {
        const char* pKey;
        const char* pValue;
    } spore_arg_t;

    // parser
    spore_parser_t* spore_parser_create();
    void spore_parser_destroy(spore_parser_t* hParser);
    const char* spore_parser_get_raw(spore_parser_t* hParser);
    spore_parser_type_t spore_parser_get_type(spore_parser_t* hParser);
    bool spore_parser_has_error(spore_parser_t* hParser);
    const char* spore_parser_get_error_code(spore_parser_t* hParser);
    const char* spore_parser_get_error_what(spore_parser_t* hParser);

    // message
    spore_message_t* spore_message_create();
    void spore_message_destroy(spore_message_t* hMessage);
    const char* spore_message_get_capability(spore_message_t* hMessage);
    const char* spore_message_get_handle(spore_message_t* hMessage);
    const char* spore_message_get_stream_field(spore_message_t* hMessage);
    const char* spore_message_get_stream_text(spore_message_t* hMessage, size_t* pSize);
    const char** spore_message_get_stream_fields(spore_message_t* hMessage, size_t* pNum);
    const spore_arg_t* spore_message_get_args(spore_message_t* hMessage, size_t* pNum);
    const char** spore_message_get_flags(spore_message_t* hMessage, size_t* pNum);

    // Parse one frame, replacing the contents of hMessage.
    // watch attach <capability> [args/flags] ~handle
    // watch emit ~handle [args/flags]
    // watch detach ~handle
    // watch end ~handle [args/flags]
    // An attach acknowledgement (~handle:capability ok ...) is a RESPONSE.
    // guard check <capability> [args/flags] ~handle
    // mutate apply <capability> [args/flags] ~handle
    void spore_parse(spore_parser_t* hParser,
                     const char* pRaw,
                     size_t sz,
                     spore_message_t* hmessage);

    // validate
    void spore_validate(spore_parser_t* hParser, spore_message_t* hMessage);

#ifdef __cplusplus
}
#endif
#endif  // SPORE_PARSER_H