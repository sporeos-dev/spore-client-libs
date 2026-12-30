# Spore Go quick reference

## Setup

Go 1.25+, cgo, and a C/C++ toolchain. From the repository root:

```sh
make -C parser release
make -C spore_c release
```

From your app's Go module, use the checkout with the built native libraries:

```sh
go mod edit -replace github.com/sporeos-dev/spore-client-libs/spore_go=/path/to/spore-client-libs/spore_go
go get github.com/sporeos-dev/spore-client-libs/spore_go
CGO_ENABLED=1 go run .
```

Run with a Spore hub and a manifest for your node. Register callbacks before
listening. `Listen` blocks and sends `READY` at startup; `WithReady` runs setup
before `READY`. Import `request`, `response`, `publish`, `witness`, and `watch`
from subpackages of the same module as needed below.

```go
package main

import (
	"log"

	spore "github.com/sporeos-dev/spore-client-libs/spore_go"
)

func main() {
	c := spore.New("com.example.node").WithDefaultErrorHandler()
	if err := c.Connect(); err != nil {
		log.Fatal(err)
	}
	defer c.Disconnect()

	// Register callbacks here.
	if err := c.Listen(); err != nil {
		log.Print(err)
	}
}
```

Request, response, publish, and witness callback messages are borrowed. Copy
values you need later. Watch frames and stream events are safe to keep.

## Send a request and receive its reply

```go
c.OnResponse(func(r *response.Response, rejection *response.ResponseError) {
	if rejection != nil {
		log.Printf("%s: %s", rejection.Handle(), rejection.Code())
		return
	}
	log.Printf("ok: %s", r.Handle())
})

if err := c.SendRequest(request.New("echo.say", "req-1").WithArg("text", "hello")); err != nil {
	log.Print(err)
}
```

Match replies by handle. For a blocking call, use `SendRequestAndWait` with
`Listen` running in another goroutine; not from a listener callback.

## Handle a request and send a response

```go
c.OnRequest(func(r *request.Request) {
	text, ok := r.Arg("text")
	if !ok {
		if err := c.SendResponseError(r.Error("Missing.Echo", "text is required")); err != nil {
			log.Print(err)
		}
		return
	}
	if err := c.SendResponse(r.Response().WithArg("text", text)); err != nil {
		log.Print(err)
	}
})
```

## Guard checks

Register `OnGuard` and reply with
`c.SendResponse(r.Response().WithArg("allowed", "true"))` (or `"false"`).

## Mutate requests

Register `OnMutate` and reply with only the arguments to add or replace.

## Publish

Publish only to a topic your node declares.

```go
if err := c.SendPublish(publish.New("clock.ticked").WithArg("time", "08:00")); err != nil {
	log.Print(err)
}
```

## Subscribe and unsubscribe

```go
c.OnPublish(func(p *publish.Publish) {
	log.Printf("topic: %s", p.Topic())
})
sub := request.New("dev.sporeos.SPORE.topic.subscribe", "sub-1").WithArg("topic", "clock.ticked")
if err := c.SendRequest(sub); err != nil {
	log.Print(err)
}

// Later, after the subscribe reply.
unsub := request.New("dev.sporeos.SPORE.topic.unsubscribe", "unsub-1").WithArg("topic", "clock.ticked")
if err := c.SendRequest(unsub); err != nil {
	log.Print(err)
}
```

Check both replies with `OnResponse`. Subscribe again after reconnecting.

## Receive and send witness messages

Declare the `witness` role to receive hub traffic; no subscription is needed.

```go
c.OnWitness(func(w *witness.Witness) {
	log.Printf("%q", w.Body())
})
if err := c.SendWitness(witness.New("clock started")); err != nil {
	log.Print(err)
}
```

## Watcher: attach, receive events, detach

```go
c.OnWatchEmit(func(event *watch.Frame) {
	log.Printf("%s changed: %q", event.Handle(), event.ArgIf("path", ""))
})
c.OnWatchEnd(func(event *watch.Frame) {
	log.Printf("watch ended: %s", event.Handle())
})
attach := watch.Attach("filesystem.changes", "watch-1").WithArg("path", "/notes")
if err := c.SendWatch(attach); err != nil {
	log.Print(err)
}

// Later, after an ok reply through OnResponse.
if err := c.SendWatch(watch.Detach("watch-1")); err != nil {
	log.Print(err)
}
```

Match the attach reply by handle in `OnResponse`; a successful send is not
acceptance. After `ok`, `Detach` asks the provider to stop. `OnWatchEnd` confirms it.

## Watchee: accept, emit, end

Declare the watch under `watches` and grant the caller access by fully
qualified name. The provider must already be connected.

```go
c.OnWatchAttach(func(attach *watch.Frame) {
	if _, ok := attach.Arg("path"); !ok {
		if err := c.RejectWatch(attach, "Missing.Filesystem", "path is required"); err != nil {
			log.Print(err)
		}
		return
	}
	// Start tracking the requested path by handle.
	if err := c.AcceptWatch(attach); err != nil {
		log.Print(err)
		return
	}

	// Example event; in a real provider, send this when a change occurs.
	event := watch.Emit(attach.Handle()).WithArg("path", "/notes/today.md")
	if err := c.SendWatch(event); err != nil {
		log.Print(err)
	}
})
c.OnWatchDetach(func(detach *watch.Frame) {
	// Stop tracking this handle, then end it.
	if err := c.SendWatch(watch.End(detach.Handle()).WithFlag("detached")); err != nil {
		log.Print(err)
	}
})
```

Read the caller with `attach.Arg("cast")`. The provider can also send `End`
without a detach, for example with a `fired` flag.

## Stream a response

```go
c.OnRequest(func(r *request.Request) {
	s, err := c.StartStream(r.Stream().WithStream("output"))
	if err != nil {
		log.Print(err)
		return
	}
	if err := s.Chunk("output", "hello\n"); err != nil {
		log.Print(err)
		return
	}
	if err := s.Close("output"); err != nil {
		log.Print(err)
		return
	}
	if err := s.Complete(); err != nil {
		log.Print(err)
	}
})
```

Use `OnStream` to receive chunks; the final reply still uses `OnResponse`.
