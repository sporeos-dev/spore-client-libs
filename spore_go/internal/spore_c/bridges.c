/*
 * Copyright 2026 Matt Harrison
 * SPDX-License-Identifier: Apache-2.0
 */

#include "_cgo_export.h"
#include "spore_c.h"

spore_handler_t* registerRequestHandler(spore_client_t* c) {
    return spore_client_register_request_handler(c, (spore_request_fn)goRequestBridge);
}
static void guardBridge(spore_client_t* c, const spore_request_t* r) {
    goGuardBridge(c, (spore_request_t*)r);
}
spore_handler_t* registerGuardHandler(spore_client_t* c) {
    return spore_client_register_guard_handler(c, guardBridge);
}
static void mutateBridge(spore_client_t* c, const spore_request_t* r) {
    goMutateBridge(c, (spore_request_t*)r);
}
spore_handler_t* registerMutateHandler(spore_client_t* c) {
    return spore_client_register_mutate_handler(c, mutateBridge);
}
spore_handler_t* registerResponseHandler(spore_client_t* c) {
    return spore_client_register_response_handler(c, (spore_response_fn)goResponseBridge);
}
spore_handler_t* registerStreamHandler(spore_client_t* c) {
    return spore_client_register_stream_handler(c, (spore_stream_fn)goStreamBridge);
}
spore_handler_t* registerStreamOpenHandler(spore_client_t* c) {
    return spore_client_register_stream_open_handler(c, (spore_stream_fn)goStreamOpenBridge);
}
spore_handler_t* registerStreamCloseHandler(spore_client_t* c) {
    return spore_client_register_stream_close_handler(c, (spore_stream_fn)goStreamCloseBridge);
}
static void watchBridge(spore_client_t* c, const spore_watch_t* frame) {
    goWatchBridge(c, (spore_watch_t*)frame);
}
spore_handler_t* registerWatchHandler(spore_client_t* c, spore_watch_kind_t kind) {
    switch (kind) {
        case SPORE_WATCH_ATTACH:
            return spore_client_register_watch_attach_handler(c, watchBridge);
        case SPORE_WATCH_DETACH:
            return spore_client_register_watch_detach_handler(c, watchBridge);
        case SPORE_WATCH_EMIT:
            return spore_client_register_watch_emit_handler(c, watchBridge);
        case SPORE_WATCH_END:
            return spore_client_register_watch_end_handler(c, watchBridge);
        default:
            return NULL;
    }
}
spore_handler_t* registerWitnessHandler(spore_client_t* c) {
    return spore_client_register_witness_handler(c, (spore_witness_fn)goWitnessBridge);
}
spore_handler_t* registerPublishHandler(spore_client_t* c) {
    return spore_client_register_publish_handler(c, (spore_publish_fn)goPublishBridge);
}
spore_handler_t* registerParseErrorHandler(spore_client_t* c) {
    return spore_client_register_parse_error_handler(c, (spore_parse_error_fn)goParseErrorBridge);
}
void setReadyHandler(spore_client_t* c) {
    spore_client_set_ready_handler(c, (spore_ready_fn)goReadyBridge);
}
