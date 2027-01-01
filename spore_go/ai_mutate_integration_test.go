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
	"github.com/sporeos-dev/spore-client-libs/spore_go/request"
)

func TestMutateUsesSeparateHandler(t *testing.T) {
	c := New("test.mutate")
	peer, err := sporec.TestStreamSocket(c.h)
	if err != nil {
		runtime.SetFinalizer(c, nil)
		c.destroy()
		t.Fatal(err)
	}
	done := make(chan error, 1)
	listening := false
	t.Cleanup(func() {
		peer.Close()
		if listening {
			select {
			case err := <-done:
				if err != nil {
					t.Error(err)
				}
			case <-time.After(5 * time.Second):
				t.Error("listener did not stop")
				return
			}
		}
		runtime.SetFinalizer(c, nil)
		c.destroy()
	})
	if err := peer.SetDeadline(time.Now().Add(5 * time.Second)); err != nil {
		t.Fatal(err)
	}

	c.OnRequest(func(r *request.Request) { t.Errorf("ordinary handler received %q", r.Raw()) })
	c.OnGuard(func(r *request.Request) { t.Errorf("guard handler received %q", r.Raw()) })
	h := c.OnMutate(func(r *request.Request) {
		if r.Command() != "thermostat.set" || r.Handle() != "m1" || r.ArgIf("temperature", "") != "68" {
			t.Errorf("unexpected mutation: %q", r.Raw())
		}
		if err := c.SendResponse(r.Response().WithArg("temperature", "20").WithArg("unit", "C")); err != nil {
			t.Error(err)
		}
	})
	if h == nil {
		t.Fatal("mutate handler registration failed")
	}
	listening = true
	go func() { done <- c.Listen() }()

	reader := bufio.NewReader(peer)
	expect := func(want string) {
		t.Helper()
		if got, err := reader.ReadString('\n'); err != nil || got != want+"\n" {
			t.Fatalf("frame = %q, err = %v; want %q", got, err, want)
		}
	}
	expect("READY")
	if _, err := io.WriteString(peer, "mutate apply thermostat.set temperature=68 unit=F ~m1\n"); err != nil {
		t.Fatal(err)
	}
	expect("~m1:thermostat.set ok temperature=20 unit=C")
}
