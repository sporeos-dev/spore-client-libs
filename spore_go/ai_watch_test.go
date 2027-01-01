// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package spore

import (
	"runtime"
	"strings"
	"testing"

	"github.com/sporeos-dev/spore-client-libs/spore_go/watch"
)

func TestWatchBuilderWireFormat(t *testing.T) {
	for _, test := range []struct {
		builder *watch.Builder
		wire    string
	}{
		{watch.Attach("filesystem.changes", "h1").WithArg("path", "/my notes"), "watch attach filesystem.changes path=\"/my notes\" ~h1\n"},
		{watch.Emit("h1").WithArg("path", "/my notes/today.md").WithArg("change", "modified"), "watch emit ~h1 change=modified path=\"/my notes/today.md\"\n"},
		{watch.Detach("h1"), "watch detach ~h1\n"},
		{watch.End("h2").WithFlag("fired").WithArg("label", "morning alarm"), "watch end ~h2 label=\"morning alarm\" fired\n"},
	} {
		if got, err := test.builder.Serialize(); err != nil || got != test.wire {
			t.Errorf("Serialize() = %q, %v; want %q", got, err, test.wire)
		}
	}
}

func TestWatchInvalidArgumentsAndDisconnectedSend(t *testing.T) {
	for _, builder := range []*watch.Builder{
		nil,
		watch.Attach("bad capability", "h"),
		watch.End("h\x00hidden"),
		watch.Emit("h").WithArg("name", "a\x00b"),
		watch.Detach("h").WithFlag("fired"),
	} {
		if got, err := builder.Serialize(); err == nil || got != "" {
			t.Errorf("invalid builder serialized as %q, %v", got, err)
		}
	}
	client := New("test.watch.disconnected")
	t.Cleanup(func() {
		runtime.SetFinalizer(client, nil)
		client.destroy()
	})
	if err := client.SendWatch(watch.Emit("h")); err == nil || !strings.Contains(err.Error(), "not connected") {
		t.Errorf("SendWatch on disconnected client = %v", err)
	}
	if err := client.AcceptWatch(nil); err == nil {
		t.Error("AcceptWatch accepted a nil frame")
	}
}
