//go:build ai_stream_test && (darwin || linux)

// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package spore

import (
	"bufio"
	"io"
	"runtime"
	"strings"
	"testing"
	"time"

	sporec "github.com/sporeos-dev/spore-client-libs/spore_go/internal/spore_c"
	"github.com/sporeos-dev/spore-client-libs/spore_go/request"
)

func TestGuardChecksUseSeparateHandler(t *testing.T) {
	c := New("test.guard")
	listening := false
	t.Cleanup(func() {
		if !listening {
			runtime.SetFinalizer(c, nil)
			c.destroy()
		}
	})
	peer, err := sporec.TestStreamSocket(c.h)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { peer.Close() })
	if err := peer.SetDeadline(time.Now().Add(5 * time.Second)); err != nil {
		t.Fatal(err)
	}

	c.OnRequest(func(r *request.Request) {
		if err := c.SendResponse(r.Response().WithFlag("ordinary")); err != nil {
			t.Error(err)
		}
	})
	parseErrors := make(chan string, 2)
	c.OnParseError(func(code, _, raw string) { parseErrors <- code + " " + raw })
	var guard *Handler
	guard = c.OnGuard(func(r *request.Request) {
		c.Off(guard)
		if r.Command() != "xyz.pqr" || r.Handle() != "guard-a7f3" ||
			r.ArgIf("path", "") != "/my notes" || !r.Flag("recursive") {
			t.Errorf("unexpected check: %q", r.Raw())
		}
		if err := c.SendResponse(r.Response().WithArg("allowed", "false")); err != nil {
			t.Error(err)
		}
	})
	if guard == nil {
		t.Fatal("guard handler registration failed")
	}
	done := make(chan error, 1)
	listening = true
	go func() { done <- c.Listen() }()
	t.Cleanup(func() {
		peer.Close()
		select {
		case err := <-done:
			listening = false
			if err != nil {
				t.Error(err)
			}
		case <-time.After(5 * time.Second):
			t.Error("listener did not stop")
		}
	})

	reader := bufio.NewReader(peer)
	expect := func(want string) {
		t.Helper()
		if got, err := reader.ReadString('\n'); err != nil || got != want+"\n" {
			t.Fatalf("frame = %q, err = %v; want %q", got, err, want)
		}
	}
	expect("READY")
	const malformed = "guard check xyz.pqr ~other ~duplicate"
	if _, err := io.WriteString(peer, malformed+"\n"+
		"guard check xyz.pqr path=\"/my notes\" recursive ~guard-a7f3\n"+
		"guard check xyz.pqr ~unregistered\n"+
		"xyz.pqr ~normal\n"); err != nil {
		t.Fatal(err)
	}
	expect("~guard-a7f3:xyz.pqr ok allowed=false")
	expect("~normal:xyz.pqr ok ordinary")
	select {
	case got := <-parseErrors:
		if strings.TrimSpace(got) != "Malformed "+malformed {
			t.Errorf("unexpected parse error: %q", got)
		}
	default:
		t.Error("duplicate guard handle was not rejected")
	}
}
