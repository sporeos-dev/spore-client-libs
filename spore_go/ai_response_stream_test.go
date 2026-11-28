// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package spore

import (
	"strings"
	"testing"

	"github.com/sporeos-dev/spore-client-libs/spore_go/request"
)

func TestOpenStreamReportsInvalidRequestAndSendFailure(t *testing.T) {
	client := New("test.stream")
	if _, err := client.OpenStream(nil, "output"); err == nil {
		t.Fatal("nil request accepted")
	}
	req := request.New("alias.run", "h")
	if _, err := client.OpenStream(req, "bad\x00field"); err == nil || !strings.Contains(err.Error(), "invalid") {
		t.Fatalf("opening with NUL = %v", err)
	}
	if _, err := client.OpenStream(req, "output"); err == nil || !strings.Contains(err.Error(), "not connected") {
		t.Fatalf("opening on disconnected client = %v", err)
	}
}

func TestStreamInputReachesSharedValidation(t *testing.T) {
	client := New("test.stream")
	req := request.New("example.run", "h")
	for _, fields := range [][]string{nil, {"output", "output"}, {"bad\nfield"}, {"bad\x00field"}, {"capture"}, {"spore.time"}} {
		if _, err := client.OpenStream(req, fields...); err == nil || !strings.Contains(err.Error(), "invalid") {
			t.Errorf("opening with fields %q = %v", fields, err)
		}
	}
}
