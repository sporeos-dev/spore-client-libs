// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package spore

import (
	"strings"
	"testing"

	"github.com/sporeos-dev/spore-client-libs/spore_go/request"
)

func TestOpenStreamReportsInvalidIdentityAndDisconnected(t *testing.T) {
	client := New("test.stream")
	for _, identity := range [][2]string{{"", "alias.run"}, {"h", ""}, {"bad\x00handle", "alias.run"}} {
		if _, err := client.OpenStream(identity[0], identity[1], "output"); err == nil || !strings.Contains(err.Error(), "invalid") {
			t.Errorf("opening with identity %q = %v", identity, err)
		}
	}
	if _, err := client.OpenStream("h", "alias.run", "output"); err == nil || !strings.Contains(err.Error(), "not connected") {
		t.Fatalf("opening on disconnected client = %v", err)
	}
}

func TestStreamInputReachesSharedValidation(t *testing.T) {
	client := New("test.stream")
	for _, fields := range [][]string{nil, {"output", "output"}, {"bad\nfield"}, {"bad\x00field"}, {"capture"}, {"spore.time"}} {
		if _, err := client.OpenStream("h", "example.run", fields...); err == nil || !strings.Contains(err.Error(), "invalid") {
			t.Errorf("opening with fields %q = %v", fields, err)
		}
	}
}

func TestStartStreamRejectsInvalidMetadata(t *testing.T) {
	client := New("test.stream")
	req := request.New("example.run", "h")
	if _, err := client.StartStream(nil); err == nil {
		t.Fatal("nil builder accepted")
	}
	if _, err := client.StartStream(req.Stream().WithArg("format", "text")); err == nil || !strings.Contains(err.Error(), "invalid") {
		t.Fatalf("opening without a streamed field = %v", err)
	}
	if _, err := client.StartStream(req.Stream().WithStream("output").WithArg("output", "ordinary")); err == nil || !strings.Contains(err.Error(), "invalid") {
		t.Fatalf("opening with an arg/stream name conflict = %v", err)
	}
}
