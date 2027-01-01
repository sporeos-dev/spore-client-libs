# Spore C quick reference

## Setup

Build from the repository root. Example static link on Linux/macOS:

```sh
make -C parser release
make -C spore_c release
cc -I spore_c/include -c node.c -o node.o
c++ node.o dist/libspore_c.a dist/libspore_parser.a -pthread -o node
```

Run with a Spore hub and a manifest for your node. Register callbacks before
listening. `spore_client_listen` blocks and sends `READY` at startup; use
`spore_client_set_ready_handler` for setup that must run before `READY`.

```c
#include "spore_c.h"
#include <stdio.h>

int main(void)
{
    spore_client_t *c = spore_client_create("com.example.node");
    spore_client_connect(c);
    if (spore_client_has_error(c)) {
        fprintf(stderr, "%s\n", spore_client_get_error_what(c));
        spore_client_destroy(c);
        return 1;
    }

    /* Register callbacks here. */
    spore_client_listen(c);
    spore_client_disconnect(c);
    spore_client_destroy(c);
}
```

Incoming messages are borrowed until the callback returns. Copy anything you
need later. For parse errors, register a `spore_client_register_parse_error_handler`.

## Send a request and receive its reply

```c
static void on_response(spore_client_t *c, const spore_response_t *reply,
                        const spore_response_error_t *error)
{
    (void)c;
    if (error)
        fprintf(stderr, "%s: %s\n", spore_response_error_get_handle(error),
                spore_response_error_get_code(error));
    else
        printf("ok: %s\n", spore_response_get_handle(reply));
}

static void send_request(spore_client_t *c, const char *command,
                         const char *handle, const char *key, const char *value)
{
    spore_request_t *r = spore_request_create();
    spore_request_set_command(r, command);
    spore_request_set_handle(r, handle);
    spore_request_add_arg(r, key, value);
    spore_request_send(c, r);
    spore_request_destroy(r);
}
```

```c
spore_client_register_response_handler(c, on_response);
send_request(c, "echo.say", "req-1", "text", "hello");
```

Match replies by handle. For a blocking call, use `spore_client_send_and_wait`
with `spore_client_listen` running on another thread; not from a listener callback.

## Handle a request and send a response

Register `on_request` with `spore_client_register_request_handler(c, on_request)`.

```c
static void on_request(spore_client_t *c, const spore_request_t *r)
{
    const char *text = spore_request_get_arg(r, "text");
    if (!text) {
        spore_request_respond_error(c, r, "Missing.Echo", "text is required");
        return;
    }

    spore_response_t *reply = spore_response_create_from_request(r);
    spore_response_add_arg(reply, "text", text);
    spore_response_send(c, reply);
    spore_response_destroy(reply);
}
```

## Guard checks

Register `spore_client_register_guard_handler`. Use the normal response helpers
to reply on the check's handle with `allowed=true` or `allowed=false`.

## Mutate requests

Register `spore_client_register_mutate_handler` and reply with only the
arguments to add or replace.

## Publish

Publish only to a topic your node declares.

```c
spore_publish_t *p = spore_publish_create();
spore_publish_set_topic(p, "clock.ticked");
spore_publish_add_arg(p, "time", "08:00");
spore_publish_send(c, p);
spore_publish_destroy(p);
```

## Subscribe and unsubscribe

```c
static void on_publish(spore_client_t *c, const spore_publish_t *p)
{
    (void)c;
    printf("topic: %s\n", spore_publish_get_topic(p));
}
```

```c
spore_client_register_publish_handler(c, on_publish);
send_request(c, "dev.sporeos.SPORE.topic.subscribe", "sub-1", "topic", "clock.ticked");

/* Later, after the subscribe reply. */
send_request(c, "dev.sporeos.SPORE.topic.unsubscribe", "unsub-1", "topic", "clock.ticked");
```

Check both replies with the response handler. Subscribe again after reconnecting.

## Receive and send witness messages

Declare the `witness` role to receive hub traffic; no subscription is needed.

```c
static void on_witness(spore_client_t *c, const spore_witness_t *w)
{
    (void)c;
    const char *body = spore_witness_get_body(w);
    /* Process body in the callback. */
    (void)body;
}
```

```c
spore_client_register_witness_handler(c, on_witness);

spore_witness_t *w = spore_witness_create();
spore_witness_set_body(w, "clock started");
spore_witness_send(c, w);
spore_witness_destroy(w);
```

## Watcher: attach, receive events, detach

```c
static void on_watch_emit(spore_client_t *c, const spore_watch_t *event)
{
    (void)c;
    const char *path = spore_watch_get_arg(event, "path");
    if (path)
        printf("%s changed: %s\n", spore_watch_get_handle(event), path);
}

static void on_watch_end(spore_client_t *c, const spore_watch_t *event)
{
    (void)c;
    printf("watch ended: %s\n", spore_watch_get_handle(event));
}

/* Takes ownership of an outgoing frame. */
static void send_watch(spore_client_t *c, spore_watch_t *frame)
{
    if (spore_watch_send(c, frame) != SPORE_WATCH_OK)
        fprintf(stderr, "could not send watch frame\n");
    spore_watch_destroy(frame);
}
```

```c
spore_client_register_watch_emit_handler(c, on_watch_emit);
spore_client_register_watch_end_handler(c, on_watch_end);

spore_watch_t *attach = spore_watch_attach_create("filesystem.changes", "watch-1");
if (spore_watch_add_arg(attach, "path", "/notes"))
    send_watch(c, attach);
else
    spore_watch_destroy(attach);

/* Later, after an ok reply through on_response. */
send_watch(c, spore_watch_detach_create("watch-1"));
```

Match the attach reply by handle in `on_response`; a successful send is not
acceptance. After `ok`, `detach` asks the provider to stop. `end` confirms it.

## Watchee: accept, emit, end

Declare the watch under `watches` and grant the caller access by fully
qualified name. The provider must already be connected.

```c
static void on_watch_attach(spore_client_t *c, const spore_watch_t *attach)
{
    if (!spore_watch_get_arg(attach, "path")) {
        spore_watch_reject(c, attach, "Missing.Filesystem", "path is required");
        return;
    }
    /* Start tracking the requested path and copy the handle for later use. */
    if (spore_watch_accept(c, attach) != SPORE_WATCH_OK)
        return;

    /* Example event; in a real provider, send this when a change occurs. */
    spore_watch_t *event = spore_watch_emit_create(spore_watch_get_handle(attach));
    if (spore_watch_add_arg(event, "path", "/notes/today.md"))
        send_watch(c, event);
    else
        spore_watch_destroy(event);
}

static void on_watch_detach(spore_client_t *c, const spore_watch_t *detach)
{
    /* Stop tracking this handle, then end it. */
    spore_watch_t *end = spore_watch_end_create(spore_watch_get_handle(detach));
    if (spore_watch_add_flag(end, "detached"))
        send_watch(c, end);
    else
        spore_watch_destroy(end);
}
```

```c
spore_client_register_watch_attach_handler(c, on_watch_attach);
spore_client_register_watch_detach_handler(c, on_watch_detach);
```

Read the caller with `spore_watch_get_arg(attach, "cast")`. The provider can
also send `end` without a detach, for example with a `fired` flag.

## Stream a response

Inside a request handler, open and close each field before completing the response:

```c
spore_string_view_t field = {"output", 6};
spore_stream_t *s = NULL;
if (spore_request_stream_open(c, r, &field, 1, &s) == SPORE_STREAM_OK) {
    spore_string_view_t text = {"hello\n", 6};
    if (spore_stream_chunk(s, field, text) == SPORE_STREAM_OK &&
        spore_stream_close(s, field) == SPORE_STREAM_OK)
        spore_stream_complete(s);
    spore_stream_destroy(s);
}
```

Use `spore_client_register_stream_handler` to receive chunks; the final reply still
uses the response handler.
