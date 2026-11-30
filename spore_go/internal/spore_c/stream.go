// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package sporec

/*
#include "spore_c.h"
#include <stdlib.h>
*/
import "C"

import (
	"fmt"
	"io"
	"unsafe"
)

type Stream = C.spore_stream_t

func StreamGetHandle(stream *Stream) string {
	return C.GoString(C.spore_stream_get_handle(stream))
}

func StreamGetCommand(stream *Stream) string {
	return C.GoString(C.spore_stream_get_command(stream))
}

func StreamGetRaw(stream *Stream) string {
	return C.GoString(C.spore_stream_get_raw(stream))
}

func StreamGetField(stream *Stream) string {
	return C.GoString(C.spore_stream_get_field(stream))
}

func StreamGetText(stream *Stream) string {
	return getRaw(func(size *C.size_t) *C.char { return C.spore_stream_get_text(stream, size) })
}

func streamResult(result C.spore_stream_result_t) error {
	switch result {
	case C.SPORE_STREAM_OK:
		return nil
	case C.SPORE_STREAM_INVALID_ARGUMENT:
		return fmt.Errorf("invalid stream argument")
	case C.SPORE_STREAM_NOT_CONNECTED:
		return fmt.Errorf("stream client is not connected")
	case C.SPORE_STREAM_SEND_FAILED:
		return fmt.Errorf("failed to send stream frame")
	case C.SPORE_STREAM_CLOSED:
		return io.ErrClosedPipe
	case C.SPORE_STREAM_INVALID_STATE:
		return fmt.Errorf("invalid stream state: field is not open or fields remain open")
	default:
		return fmt.Errorf("unknown stream result: %d", result)
	}
}

func streamView(s string) (C.spore_string_view_t, func()) {
	p := C.CString(s)
	return C.spore_string_view_t{data: p, size: C.size_t(len(s))}, func() { C.free(unsafe.Pointer(p)) }
}

type StreamOpening struct {
	Handle, Capability string
	Fields, Flags      []string
	Args               [][2]string
}

func StreamOpen(client *Client, opening *StreamOpening) (*Stream, error) {
	handle, freeHandle := streamView(opening.Handle)
	defer freeHandle()
	capability, freeCapability := streamView(opening.Capability)
	defer freeCapability()
	options := make([]C.spore_stream_option_t, 0, len(opening.Args)+len(opening.Fields)+len(opening.Flags))
	for _, arg := range opening.Args {
		name, freeName := streamView(arg[0])
		defer freeName()
		value, freeValue := streamView(arg[1])
		defer freeValue()
		options = append(options, C.spore_stream_option_t{kind: C.SPORE_STREAM_OPTION_ARG, name: name, value: value})
	}
	for _, field := range opening.Fields {
		name, freeName := streamView(field)
		defer freeName()
		options = append(options, C.spore_stream_option_t{kind: C.SPORE_STREAM_OPTION_FIELD, name: name})
	}
	for _, flag := range opening.Flags {
		name, freeName := streamView(flag)
		defer freeName()
		options = append(options, C.spore_stream_option_t{kind: C.SPORE_STREAM_OPTION_FLAG, name: name})
	}
	var stream *Stream
	err := streamResult(C.spore_stream_open_with_options(client, handle, capability, unsafe.SliceData(options), C.size_t(len(options)), &stream))
	return stream, err
}

func StreamChunk(stream *Stream, field, text string) error {
	f, freeField := streamView(field)
	defer freeField()
	t, freeText := streamView(text)
	defer freeText()
	return streamResult(C.spore_stream_chunk(stream, f, t))
}

func StreamClose(stream *Stream, field string) error {
	f, free := streamView(field)
	defer free()
	return streamResult(C.spore_stream_close(stream, f))
}

func StreamComplete(stream *Stream) error {
	return streamResult(C.spore_stream_complete(stream))
}

func StreamFail(stream *Stream, code, what string) error {
	c, freeCode := streamView(code)
	defer freeCode()
	w, freeWhat := streamView(what)
	defer freeWhat()
	return streamResult(C.spore_stream_fail(stream, c, w))
}

func StreamDestroy(stream *Stream) {
	C.spore_stream_destroy(stream)
}
