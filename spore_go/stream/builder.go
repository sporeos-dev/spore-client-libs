// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

// Package stream builds opening frames for streamed responses.
package stream

import sporec "github.com/sporeos-dev/spore-client-libs/spore_go/internal/spore_c"

// Opening describes the first frame of a streamed response. It does not send anything.
type Opening struct {
	opening sporec.StreamOpening
}

func New(handle, capability string) *Opening {
	return &Opening{opening: sporec.StreamOpening{Handle: handle, Capability: capability}}
}

func (b *Opening) WithArg(key, value string) *Opening {
	b.opening.Args = append(b.opening.Args, [2]string{key, value})
	return b
}

// WithStream declares a field that can receive chunks after the stream opens.
func (b *Opening) WithStream(field string) *Opening {
	b.opening.Fields = append(b.opening.Fields, field)
	return b
}

func (b *Opening) WithFlag(flag string) *Opening {
	b.opening.Flags = append(b.opening.Flags, flag)
	return b
}

func (b *Opening) H() *sporec.StreamOpening { return &b.opening }
