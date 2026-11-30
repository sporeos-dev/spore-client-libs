// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package spore

import (
	"fmt"
	"runtime"
	"sync"

	sporec "github.com/sporeos-dev/spore-client-libs/spore_go/internal/spore_c"
	"github.com/sporeos-dev/spore-client-libs/spore_go/stream"
)

type IStreamOpen interface {
	Handle() string
	Command() string
	Field() string
	Raw() string
}

type IStream interface {
	Handle() string
	Field() string
	Text() string
	Raw() string
}

type IStreamClose interface {
	Handle() string
	Field() string
	Raw() string
}

// Stream represents a received event or an open stream for sending one
// response's fields. Received chunks cannot be used for sending. A send failure makes
// an open stream unusable.
type Stream struct {
	h       *sporec.Stream
	client  *Client
	mu      sync.Mutex
	handle  string
	command string
	field   string
	text    string
	raw     string
}

// OpenStream starts a response with the named streamed fields and no other args or flags.
func (c *Client) OpenStream(handle, capability string, fields ...string) (*Stream, error) {
	return c.startStream(&sporec.StreamOpening{Handle: handle, Capability: capability, Fields: fields})
}

// StartStream sends the opening frame and returns the live stream.
// At least one streamed field must be declared.
func (c *Client) StartStream(opening *stream.Opening) (*Stream, error) {
	if opening == nil {
		return nil, fmt.Errorf("invalid stream argument: nil opening")
	}
	return c.startStream(opening.H())
}

func (c *Client) startStream(opening *sporec.StreamOpening) (*Stream, error) {
	h, err := sporec.StreamOpen(c.h, opening)
	runtime.KeepAlive(c)
	if err != nil {
		return nil, err
	}
	s := &Stream{h: h, client: c}
	runtime.SetFinalizer(s, (*Stream).destroy)
	return s, nil
}

func (s *Stream) destroy() {
	sporec.StreamDestroy(s.h)
}

// Handle identifies the request associated with the stream.
func (s *Stream) Handle() string {
	if s.h == nil {
		return s.handle
	}
	handle := sporec.StreamGetHandle(s.h)
	runtime.KeepAlive(s)
	return handle
}

// Field identifies a received chunk's field, or the most recently sent chunk's field.
func (s *Stream) Field() string {
	if s.h == nil {
		return s.field
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	field := sporec.StreamGetField(s.h)
	runtime.KeepAlive(s)
	return field
}

// Text returns this received chunk, or the most recently sent chunk.
func (s *Stream) Text() string {
	if s.h == nil {
		return s.text
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	text := sporec.StreamGetText(s.h)
	runtime.KeepAlive(s)
	return text
}

// Command identifies the capability associated with the stream.
func (s *Stream) Command() string {
	if s.h == nil {
		return s.command
	}
	command := sporec.StreamGetCommand(s.h)
	runtime.KeepAlive(s)
	return command
}

// Raw returns the original received frame without its terminating newline.
func (s *Stream) Raw() string {
	if s.h == nil {
		return s.raw
	}
	raw := sporec.StreamGetRaw(s.h)
	runtime.KeepAlive(s)
	return raw
}

// Chunk sends text immediately without adding a newline.
func (s *Stream) Chunk(field, text string) error {
	if s.h == nil {
		return fmt.Errorf("cannot write to a received stream")
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	err := sporec.StreamChunk(s.h, field, text)
	runtime.KeepAlive(s)
	return err
}

// Close closes a field without completing the response.
func (s *Stream) Close(field string) error {
	if s.h == nil {
		return fmt.Errorf("cannot close a received stream")
	}
	err := sporec.StreamClose(s.h, field)
	runtime.KeepAlive(s)
	return err
}

// Complete sends a successful response after all fields have been closed.
func (s *Stream) Complete() error {
	if s.h == nil {
		return fmt.Errorf("cannot complete a received stream")
	}
	err := sporec.StreamComplete(s.h)
	runtime.KeepAlive(s)
	return err
}

// Fail sends an error response; unfinished fields are omitted.
// Code and what must be nonempty; what must not contain NUL.
// A nil return means the error response was sent, not that the operation succeeded.
func (s *Stream) Fail(code, what string) error {
	if s.h == nil {
		return fmt.Errorf("cannot fail a received stream")
	}
	err := sporec.StreamFail(s.h, code, what)
	runtime.KeepAlive(s)
	return err
}
