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

func StreamOpen(client *Client, req *Request, fields []string) (*Stream, error) {
	views := make([]C.spore_string_view_t, len(fields))
	for i, field := range fields {
		var free func()
		views[i], free = streamView(field)
		defer free()
	}
	var ptr *C.spore_string_view_t
	if len(views) > 0 {
		ptr = &views[0]
	}
	var stream *Stream
	err := streamResult(C.spore_stream_open(client, req, ptr, C.size_t(len(views)), &stream))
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
