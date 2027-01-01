//go:build ai_stream_test && (darwin || linux)

// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package spore

import (
	"bufio"
	"io"
	"runtime"
	"testing"
	"time"

	sporec "github.com/sporeos-dev/spore-client-libs/spore_go/internal/spore_c"
	"github.com/sporeos-dev/spore-client-libs/spore_go/response"
	"github.com/sporeos-dev/spore-client-libs/spore_go/watch"
)

func TestWatchCallerAndProviderFlows(t *testing.T) {
	client := New("test.watch")
	peer, err := sporec.TestStreamSocket(client.h)
	if err != nil {
		t.Fatal(err)
	}
	done := make(chan struct{})
	var listenErr error
	listening := false
	t.Cleanup(func() {
		peer.Close()
		if listening {
			select {
			case <-done:
				if listenErr != nil {
					t.Error(listenErr)
				}
			case <-time.After(5 * time.Second):
				t.Error("listener did not stop")
				return
			}
		}
		runtime.SetFinalizer(client, nil)
		client.destroy()
	})
	if err := peer.SetDeadline(time.Now().Add(5 * time.Second)); err != nil {
		t.Fatal(err)
	}
	reader := bufio.NewReader(peer)
	expectLine := func(want string) {
		t.Helper()
		if got, err := reader.ReadString('\n'); err != nil || got != want+"\n" {
			t.Fatalf("frame = %q, err = %v; want %q", got, err, want+"\n")
		}
	}
	send := func(wire string) {
		t.Helper()
		if _, err := io.WriteString(peer, wire); err != nil {
			t.Fatal(err)
		}
	}
	sendWatch := func(builder *watch.Builder, wire string) {
		t.Helper()
		if err := client.SendWatch(builder); err != nil {
			t.Fatal(err)
		}
		expectLine(wire)
	}

	frames := make(chan *watch.Frame, 8)
	responses := make(chan string, 1)
	emitCalls := make(chan struct{}, 2)
	parseErrors := make(chan string, 4)
	var emit *Handler
	emit = client.OnWatchEmit(func(f *watch.Frame) {
		client.Off(emit)
		emitCalls <- struct{}{}
		frames <- f
	})
	provide := func(f *watch.Frame) { frames <- f }
	if emit == nil || client.OnWatchAttach(provide) == nil ||
		client.OnWatchDetach(provide) == nil || client.OnWatchEnd(provide) == nil {
		t.Fatal("watch handler registration failed")
	}
	client.OnResponse(func(r *response.Response, _ *response.ResponseError) {
		responses <- r.Handle()
	})
	client.OnParseError(func(code, what, raw string) {
		parseErrors <- code + ": " + what + ": " + raw
	})
	go func() {
		listenErr = client.Listen()
		close(done)
	}()
	listening = true
	expectLine("READY")

	nextFrame := func(kind watch.Kind, handle string) *watch.Frame {
		t.Helper()
		select {
		case f := <-frames:
			if f.Kind() != kind || f.Handle() != handle {
				t.Fatalf("received watch %v/%s; want %v/%s", f.Kind(), f.Handle(), kind, handle)
			}
			return f
		case <-done:
			t.Fatalf("listener stopped before watch %v/%s: %v", kind, handle, listenErr)
			return nil
		case err := <-parseErrors:
			t.Fatal(err)
			return nil
		case <-time.After(5 * time.Second):
			t.Fatalf("missing watch callback %v/%s", kind, handle)
			return nil
		}
	}

	sendWatch(watch.Attach("filesystem.changes", "h1").WithArg("path", "/notes"),
		"watch attach filesystem.changes path=/notes ~h1")
	send("~h1:filesystem.changes ok capture=com.example.filesystem\n" +
		"watch emit ~h1 path=/notes/today.md empty=\"\"\n" +
		"watch emit ~h1 path=/notes/ignored.md\n")
	event := nextFrame(watch.KindEmit, "h1")
	select {
	case got := <-responses:
		if got != "h1" {
			t.Fatalf("attach response handle = %q", got)
		}
	case <-time.After(5 * time.Second):
		t.Fatal("missing attach response")
	}
	sendWatch(watch.Detach("h1"), "watch detach ~h1")
	send("watch end ~h1 detached\n")
	if f := nextFrame(watch.KindEnd, "h1"); !f.Flag("detached") {
		t.Error("end did not report detached")
	}
	if len(emitCalls) != 1 {
		t.Error("emit handler fired again after unregistering itself")
	}
	if v, ok := event.Arg("empty"); !ok || v != "" ||
		event.ArgIf("path", "") != "/notes/today.md" ||
		event.Raw() != "watch emit ~h1 path=/notes/today.md empty=\"\"\n" {
		t.Fatalf("received emit did not retain its payload: %q", event.Raw())
	}

	send("watch attach clock.alarm at=\"08:00\" ~h2\nwatch detach ~other\n")
	attach := nextFrame(watch.KindAttach, "h2")
	detach := nextFrame(watch.KindDetach, "other")
	if attach.Capability() != "clock.alarm" || attach.ArgIf("at", "") != "08:00" {
		t.Fatalf("received attach lost its identity or args: %q", attach.Raw())
	}
	if err := client.AcceptWatch(detach); err == nil {
		t.Error("AcceptWatch accepted a detach")
	}
	if err := client.AcceptWatch(attach); err != nil {
		t.Fatal(err)
	}
	expectLine("~h2:clock.alarm ok")
	sendWatch(watch.End("h2").WithFlag("fired"), "watch end ~h2 fired")
	send("watch attach clock.alarm deny ~h3\n")
	rejected := nextFrame(watch.KindAttach, "h3")
	if err := client.RejectWatch(rejected, "Denied", "watch not allowed"); err != nil {
		t.Fatal(err)
	}
	expectLine("~h3:clock.alarm error code=Denied what=\"watch not allowed\" node_error")
}
