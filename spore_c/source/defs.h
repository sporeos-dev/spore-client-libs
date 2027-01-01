/*
 * Copyright 2026 Matt Harrison
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "client.h"
#include "request.h"
#include "response.h"
#include "stream.h"
#include "witness.h"
#include "publish.h"
#include "watch.h"

// Full definitions for all opaque types forward-declared in spore_c.h.

struct spore_client_t
{
    spore::Client client;
};

// Heap-allocated token returned by register_*_handler; identifies one registration.
struct spore_handler_t
{
    enum class type_t
    {
        request,
        response,
        stream,
        stream_open,
        stream_close,
        witness,
        publish,
        parse_error,
        watch,
        guard,
        mutate
    } type;
    int id;
    spore_watch_kind_t watchKind;
    union
    {
        spore_request_fn onRequest;
        spore_response_fn onResponse;
        spore_stream_fn onStream;
        spore_watch_fn onWatch;
        spore_witness_fn onWitness;
        spore_publish_fn onPublish;
        spore_parse_error_fn onParseError;
    };
};

struct spore_request_t
{
    spore::Request request;
};

struct spore_response_t
{
    spore::Response response;
};

struct spore_response_error_t
{
    spore::ResponseError error;
};

struct spore_stream_t
{
    spore::Stream stream;
};

struct spore_witness_t
{
    spore::Witness witness;
};

struct spore_publish_t
{
    spore::Publish publish;
};

struct spore_watch_t
{
    spore::Watch watch;
};
