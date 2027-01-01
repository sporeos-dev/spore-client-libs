//go:build ai_stream_test && (darwin || linux)

// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package sporec

import (
	"bufio"
	"io"
	"testing"
	"time"
)

func TestDisconnectWakesListenerWithoutPeerClosing(t *testing.T) {
	client := ClientCreate("test.shutdown")
	peer, err := TestStreamSocket(client)
	if err != nil {
		ClientDestroy(client)
		t.Fatal(err)
	}
	t.Cleanup(func() { peer.Close() })
	if err := peer.SetDeadline(time.Now().Add(3 * time.Second)); err != nil {
		ClientDestroy(client)
		t.Fatal(err)
	}
	done := make(chan struct{})
	go func() {
		ClientListen(client)
		close(done)
	}()
	t.Cleanup(func() {
		peer.Close()
		select {
		case <-done:
			ClientDestroy(client)
		case <-time.After(3 * time.Second):
			t.Error("listener did not stop after the peer closed")
		}
	})

	reader := bufio.NewReader(peer)
	if line, err := reader.ReadString('\n'); err != nil || line != "READY\n" {
		t.Fatalf("ready = %q, %v", line, err)
	}
	ClientDisconnect(client)
	select {
	case <-done:
	case <-time.After(3 * time.Second):
		t.Fatal("disconnect did not wake listener with peer still open")
	}
	if ClientIsConnected(client) {
		t.Fatal("client is still marked connected")
	}
	if _, err := reader.ReadByte(); err != io.EOF {
		t.Fatalf("peer read error = %v, want EOF", err)
	}
}
