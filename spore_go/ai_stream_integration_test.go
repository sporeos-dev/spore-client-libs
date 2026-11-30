//go:build ai_stream_test && (darwin || linux)

// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package spore

import (
	"bufio"
	"fmt"
	"runtime"
	"testing"
	"time"

	sporec "github.com/sporeos-dev/spore-client-libs/spore_go/internal/spore_c"
	"github.com/sporeos-dev/spore-client-libs/spore_go/request"
	"github.com/sporeos-dev/spore-client-libs/spore_go/response"
)

func TestSendingStreamLifecycle(t *testing.T) {
	for _, fail := range []bool{false, true} {
		name := "success"
		if fail {
			name = "error"
		}
		t.Run(name, func(t *testing.T) {
			client := New("test.stream.sender")
			peer, err := sporec.TestStreamSocket(client.h)
			if err != nil {
				t.Fatal(err)
			}
			t.Cleanup(func() {
				peer.Close()
				runtime.SetFinalizer(client, nil)
				client.destroy()
			})
			if err := peer.SetDeadline(time.Now().Add(5 * time.Second)); err != nil {
				t.Fatal(err)
			}
			stream, err := client.OpenStream("h", "alias.run", "output", "log")
			if err != nil {
				t.Fatal(err)
			}
			t.Cleanup(func() {
				runtime.SetFinalizer(stream, nil)
				stream.destroy()
			})
			if err := stream.Complete(); err == nil {
				t.Fatal("completed with open fields")
			}
			if err := stream.Chunk("output", "hello\n"); err != nil {
				t.Fatal(err)
			}
			if err := stream.Close("output"); err != nil {
				t.Fatal(err)
			}
			if err := stream.Chunk("output", "late"); err == nil {
				t.Fatal("wrote to closed field")
			}
			if fail {
				err = stream.Fail("Execution.Node", "failed")
			} else {
				if err = stream.Close("log"); err == nil {
					err = stream.Complete()
				}
			}
			if err != nil {
				t.Fatal(err)
			}
			if err := stream.Complete(); err == nil {
				t.Fatal("completed twice")
			}
			want := []string{"~h:alias.run output=<< log=<<\n", "~h:output<< hello\\n\n", "~h:output>>\n"}
			if fail {
				want = append(want, "~h:alias.run error code=Execution.Node what=\"failed\" node_error\n")
			} else {
				want = append(want, "~h:log>>\n", "~h:alias.run ok\n")
			}
			reader := bufio.NewReader(peer)
			for _, line := range want {
				got, err := reader.ReadString('\n')
				if err != nil || got != line {
					t.Fatalf("frame = %q, err = %v; want %q", got, err, line)
				}
			}
		})
	}
}

func TestStartStreamSendsBuilderMetadataInOpeningFrame(t *testing.T) {
	client := New("test.stream.builder")
	peer, err := sporec.TestStreamSocket(client.h)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		peer.Close()
		runtime.SetFinalizer(client, nil)
		client.destroy()
	})
	if err := peer.SetDeadline(time.Now().Add(5 * time.Second)); err != nil {
		t.Fatal(err)
	}

	req := request.New("alias.run", "h").WithArg("input", "not copied").WithFlag("request-only")
	draft := req.Stream().
		WithArg("note", "<<\n{").
		WithArg("empty", "").
		WithStream("output").
		WithFlag("verbose")
	stream, err := client.StartStream(draft)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		runtime.SetFinalizer(stream, nil)
		stream.destroy()
	})
	reader := bufio.NewReader(peer)
	expectLine := func(want string) {
		t.Helper()
		got, err := reader.ReadString('\n')
		if err != nil || got != want+"\n" {
			t.Fatalf("frame = %q, err = %v; want %q", got, err, want+"\n")
		}
	}
	expectLine(`~h:alias.run empty="" note="<<\n{" verbose output=<<`)
	if err := stream.Chunk("output", "now"); err != nil {
		t.Fatal(err)
	}
	expectLine("~h:output<< now")
	if err := stream.Close("output"); err != nil {
		t.Fatal(err)
	}
	if err := stream.Complete(); err != nil {
		t.Fatal(err)
	}
	expectLine("~h:output>>")
	expectLine("~h:alias.run ok")
}

func TestStreamEventsAreInformational(t *testing.T) {
	client := New("test.stream.events")
	peer, err := sporec.TestStreamSocket(client.h)
	if err != nil {
		t.Fatal(err)
	}
	done := make(chan error, 1)
	t.Cleanup(func() {
		peer.Close()
		select {
		case <-done:
		case <-time.After(5 * time.Second):
			t.Error("listener did not stop")
		}
		runtime.SetFinalizer(client, nil)
		client.destroy()
	})
	if err := peer.SetDeadline(time.Now().Add(5 * time.Second)); err != nil {
		t.Fatal(err)
	}
	events := make(chan string, 5)
	errors := make(chan string, 1)
	openHandler := client.OnStreamOpen(func(s IStreamOpen) {
		events <- "open:" + s.Handle() + ":" + s.Command() + ":" + s.Field() + ":" + s.Raw()
	})
	client.OnStream(func(s IStream) {
		events <- "chunk:" + s.Handle() + ":" + s.Field() + ":" + s.Text() + ":" + s.Raw()
	})
	client.OnStreamClose(func(s IStreamClose) {
		events <- "close:" + s.Handle() + ":" + s.Field() + ":" + s.Raw()
	})
	client.OnParseError(func(_, what, _ string) { errors <- what })
	client.OnResponse(func(r *response.Response, _ *response.ResponseError) {
		events <- "response:" + r.Handle()
	})
	if openHandler == nil {
		t.Fatal("opening handler registration failed")
	}
	go func() { done <- client.Listen() }()
	if ready, err := bufio.NewReader(peer).ReadString('\n'); err != nil || ready != "READY\n" {
		t.Fatalf("ready = %q, err = %v", ready, err)
	}
	if _, err := fmt.Fprint(peer, "~h:alias.run note=\"<<\" output=<< log=<<\n~h:output<< hello\\n\n~h:output>>\n~h:alias.run ok output=hello\n"); err != nil {
		t.Fatal(err)
	}
	want := []string{
		`open:h:alias.run:output:~h:alias.run note="<<" output=<< log=<<`,
		`open:h:alias.run:log:~h:alias.run note="<<" output=<< log=<<`,
		"chunk:h:output:hello\n:~h:output<< hello\\n",
		"close:h:output:~h:output>>",
		"response:h",
	}
	for _, expected := range want {
		select {
		case got := <-events:
			if got != expected {
				t.Fatalf("event = %q, want %q", got, expected)
			}
		case parseError := <-errors:
			t.Fatalf("parse error: %s", parseError)
		case <-time.After(5 * time.Second):
			t.Fatalf("timed out waiting for %q", expected)
		}
	}
	client.Off(openHandler)
	if _, err := fmt.Fprint(peer, "~other:alias.run output=<<\n~other:output<< next\n"); err != nil {
		t.Fatal(err)
	}
	select {
	case got := <-events:
		if got != "chunk:other:output:next:~other:output<< next" {
			t.Fatalf("event after removing open handler = %q", got)
		}
	case parseError := <-errors:
		t.Fatalf("parse error: %s", parseError)
	case <-time.After(5 * time.Second):
		t.Fatal("timed out waiting for chunk after removing open handler")
	}
}

func TestOnStreamReceivesChunksBeforeResponse(t *testing.T) {
	client := New("test.stream.integration")
	peer, err := sporec.TestStreamSocket(client.h)
	if err != nil {
		t.Fatal(err)
	}
	done := make(chan error, 1)
	started := false
	t.Cleanup(func() {
		peer.Close()
		if started {
			select {
			case err := <-done:
				if err != nil {
					t.Errorf("listen: %v", err)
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

	chunks := make(chan IStream, 2)
	responses := make(chan string, 1)
	registrationErrors := make(chan struct{}, 1)
	var firstHandler *Handler
	firstHandler = client.OnStream(func(s IStream) {
		client.Off(firstHandler)
		if client.OnStream(func(next IStream) { chunks <- next }) == nil {
			registrationErrors <- struct{}{}
		}
		chunks <- s
	})
	if firstHandler == nil {
		t.Fatal("stream handler registration failed")
	}
	client.OnResponse(func(r *response.Response, e *response.ResponseError) {
		if e != nil {
			responses <- "error:" + e.Code()
			return
		}
		value, _ := r.Arg("output")
		responses <- value
	})
	started = true
	go func() { done <- client.Listen() }()

	ready, err := bufio.NewReader(peer).ReadString('\n')
	if err != nil || ready != "READY\n" {
		t.Fatalf("ready = %q, err = %v", ready, err)
	}
	if _, err := fmt.Fprint(peer, "~h:output<< first\\n\n"); err != nil {
		t.Fatal(err)
	}
	var first IStream
	select {
	case first = <-chunks:
	case <-time.After(5 * time.Second):
		t.Fatal("first chunk was not delivered")
	}
	select {
	case <-registrationErrors:
		t.Fatal("stream handler re-registration failed")
	default:
	}
	select {
	case <-responses:
		t.Fatal("response arrived before the stream completed")
	default:
	}
	if _, err := fmt.Fprint(peer, "~h:output<<  \\\\x\\q\\t \n~h:alias.run ok output=complete\n"); err != nil {
		t.Fatal(err)
	}
	var second IStream
	select {
	case second = <-chunks:
	case <-time.After(5 * time.Second):
		t.Fatal("second chunk was not delivered")
	}
	select {
	case value := <-responses:
		if value != "complete" {
			t.Fatalf("response output = %q", value)
		}
	case <-time.After(5 * time.Second):
		t.Fatal("final response was not delivered")
	}
	if first.Handle() != "h" || first.Field() != "output" || first.Text() != "first\n" {
		t.Fatalf("first chunk = %q %q %q", first.Handle(), first.Field(), first.Text())
	}
	if second.Handle() != "h" || second.Field() != "output" || second.Text() != " \\x\\q\t " {
		t.Fatalf("second chunk = %q %q %q", second.Handle(), second.Field(), second.Text())
	}
}
