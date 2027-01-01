// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "spore_c.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NODE_ID "com.example.template.c"
#define STATE_RETRIEVE "dev.sporeos.SPORE.state.retrieve"
#define STATE_PERSIST "dev.sporeos.SPORE.state.persist"
#define STATE_KEY "greeting"
#define DEFAULT_GREETING "Hello from C"

static _Atomic(char *) greeting;

static spore_response_t *state_request(spore_client_t *client, const char *command,
                                       const char *handle, const char *body)
{
    spore_request_t *request = spore_request_create();
    spore_request_set_command(request, command);
    spore_request_set_handle(request, handle);
    spore_request_add_arg(request, "key", STATE_KEY);
    if (body)
        spore_request_add_arg(request, "body", body);

    const char *raw = NULL;
    if (spore_client_send_and_wait(client, request, 5000))
        raw = spore_request_get_response(request);
    spore_response_t *reply = raw ? spore_response_create_from_raw(raw, strlen(raw)) : NULL;
    spore_request_destroy(request);

    if (!reply) {
        const char *what = spore_client_get_error_what(client);
        fprintf(stderr, "%s: %s\n", command, what ? what : "no usable reply");
        return NULL;
    }
    if (!spore_response_has_flag(reply, "ok")) {
        const char *what = spore_response_get_arg(reply, "what");
        fprintf(stderr, "%s: %s\n", command, what ? what : "expected an ok reply");
        spore_response_destroy(reply);
        return NULL;
    }
    return reply;
}

static bool on_ready(spore_client_t *client)
{
    // The ready callback runs separately from the listener and may wait for replies.
    spore_response_t *reply = state_request(client, STATE_RETRIEVE, "template-c-load", NULL);
    if (!reply)
        return false;

    const char *text = spore_response_get_arg(reply, "body");
    if (spore_response_has_flag(reply, "empty")) {
        spore_response_destroy(reply);
        text = DEFAULT_GREETING;
        reply = state_request(client, STATE_PERSIST, "template-c-save", text);
        if (!reply)
            return false;
    }

    char *copy = text ? malloc(strlen(text) + 1) : NULL;
    if (!copy) {
        fprintf(stderr, "could not load greeting: %s\n", text ? "out of memory" : "missing body");
        spore_response_destroy(reply);
        return false;
    }
    strcpy(copy, text);
    spore_response_destroy(reply);
    atomic_store(&greeting, copy);
    return true;
}

static void on_request(spore_client_t *client, const spore_request_t *request)
{
    const char *text = atomic_load(&greeting);
    if (!text) {
        spore_request_respond_error(client, request, "NotReady.Template", "greeting not loaded");
        return;
    }

    spore_response_t *reply = spore_response_create_from_request(request);
    spore_response_add_arg(reply, "text", text);
    spore_response_send(client, reply);
    spore_response_destroy(reply);
    if (spore_client_has_error(client))
        fprintf(stderr, "send reply: %s\n", spore_client_get_error_what(client));
}

int main(void)
{
    spore_client_t *client = spore_client_create(NODE_ID);
    spore_client_connect(client);
    if (!spore_client_is_connected(client)) {
        const char *what = spore_client_get_error_what(client);
        fprintf(stderr, "connect: %s\n", what ? what : "could not connect");
        spore_client_destroy(client);
        return EXIT_FAILURE;
    }

    spore_client_set_ready_handler(client, on_ready);
    spore_client_register_request_handler(client, on_request);
    spore_client_listen(client);

    spore_client_destroy(client);
    char *text = atomic_load(&greeting);
    int result = text ? EXIT_SUCCESS : EXIT_FAILURE;
    free(text);
    return result;
}
