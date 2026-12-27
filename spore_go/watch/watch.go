// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

// Package watch builds watch frames and describes received watch messages.
// Applications track their own watches by handle.
package watch

import (
	"maps"
	"slices"

	sporec "github.com/sporeos-dev/spore-client-libs/spore_go/internal/spore_c"
)

type Kind uint8

const (
	KindAttach Kind = Kind(sporec.WatchAttach)
	KindDetach Kind = Kind(sporec.WatchDetach)
	KindEmit   Kind = Kind(sporec.WatchEmit)
	KindEnd    Kind = Kind(sporec.WatchEnd)
)

// Builder describes one outgoing frame. Pass handles without the wire '~' prefix.
// Invalid arguments are reported when serializing or sending the frame.
type Builder struct {
	builder sporec.WatchBuilder
}

// Attach asks a provider to start a watch. The provider replies with a regular response.
func Attach(capability, handle string) *Builder {
	return &Builder{builder: sporec.WatchBuilder{Kind: sporec.WatchAttach, Handle: handle, Capability: capability}}
}

// Detach asks the provider to stop a watch. It takes no arguments or flags.
func Detach(handle string) *Builder {
	return &Builder{builder: sporec.WatchBuilder{Kind: sporec.WatchDetach, Handle: handle}}
}

// Emit delivers an event without ending the watch.
func Emit(handle string) *Builder {
	return &Builder{builder: sporec.WatchBuilder{Kind: sporec.WatchEmit, Handle: handle}}
}

// End terminates a watch and can carry a final event.
func End(handle string) *Builder {
	return &Builder{builder: sporec.WatchBuilder{Kind: sporec.WatchEnd, Handle: handle}}
}

func (b *Builder) WithArg(key, value string) *Builder {
	b.builder.Args = append(b.builder.Args, [2]string{key, value})
	return b
}

func (b *Builder) WithFlag(flag string) *Builder {
	b.builder.Flags = append(b.builder.Flags, flag)
	return b
}

// Serialize returns the wire frame including its terminating newline.
func (b *Builder) Serialize() (string, error) {
	return sporec.WatchSerialize(b.H())
}

func (b *Builder) H() *sporec.WatchBuilder {
	if b == nil {
		return nil
	}
	return &b.builder
}

// Frame is a Go-owned copy of an incoming watch frame. It can outlive the callback.
type Frame struct {
	frame sporec.WatchFrame
}

func FromC(frame sporec.WatchFrame) *Frame { return &Frame{frame: frame} }

func (f *Frame) Kind() Kind         { return Kind(f.frame.Kind) }
func (f *Frame) Handle() string     { return f.frame.Handle }
func (f *Frame) Capability() string { return f.frame.Capability }

// Raw returns the original wire frame, including its terminating newline.
func (f *Frame) Raw() string { return f.frame.Raw }

// Arg reports whether key was present, even if its value was empty.
func (f *Frame) Arg(key string) (string, bool) {
	value, ok := f.frame.Args[key]
	return value, ok
}

func (f *Frame) ArgIf(key, def string) string {
	if value, ok := f.Arg(key); ok {
		return value
	}
	return def
}

func (f *Frame) Flag(flag string) bool { return slices.Contains(f.frame.Flags, flag) }
func (f *Frame) Args() []string        { return slices.Sorted(maps.Keys(f.frame.Args)) }
func (f *Frame) Flags() []string       { return slices.Clone(f.frame.Flags) }
