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
	"strings"
	"unsafe"
)

type WatchKind uint8

const (
	WatchAttach WatchKind = C.SPORE_WATCH_ATTACH
	WatchDetach WatchKind = C.SPORE_WATCH_DETACH
	WatchEmit   WatchKind = C.SPORE_WATCH_EMIT
	WatchEnd    WatchKind = C.SPORE_WATCH_END
)

type WatchBuilder struct {
	Kind               WatchKind
	Handle, Capability string
	Args               [][2]string
	Flags              []string
}

type WatchFrame struct {
	Kind                    WatchKind
	Handle, Capability, Raw string
	Args                    map[string]string
	Flags                   []string
}

func copyWatchFrame(frame *C.spore_watch_t, kind WatchKind) WatchFrame {
	keys := getStrings(func(out **C.char, n C.size_t) C.size_t {
		return C.spore_watch_get_arg_ids(frame, out, n)
	})
	args := make(map[string]string, len(keys))
	for _, key := range keys {
		ck := C.CString(key)
		args[key] = C.GoString(C.spore_watch_get_arg(frame, ck))
		C.free(unsafe.Pointer(ck))
	}
	return WatchFrame{
		Kind:       kind,
		Handle:     C.GoString(C.spore_watch_get_handle(frame)),
		Capability: C.GoString(C.spore_watch_get_capability(frame)),
		Raw:        getRaw(func(n *C.size_t) *C.char { return C.spore_watch_get_raw(frame, n) }),
		Args:       args,
		Flags: getStrings(func(out **C.char, n C.size_t) C.size_t {
			return C.spore_watch_get_flags(frame, out, n)
		}),
	}
}

func watchResult(result C.spore_watch_result_t) error {
	switch result {
	case C.SPORE_WATCH_OK:
		return nil
	case C.SPORE_WATCH_INVALID_ARGUMENT:
		return fmt.Errorf("invalid watch argument")
	case C.SPORE_WATCH_NOT_CONNECTED:
		return fmt.Errorf("watch client is not connected")
	case C.SPORE_WATCH_SEND_FAILED:
		return fmt.Errorf("failed to send watch frame")
	default:
		return fmt.Errorf("unknown watch result: %d", result)
	}
}

func watchContainsNUL(s string) bool { return strings.IndexByte(s, 0) >= 0 }

func newWatch(builder *WatchBuilder) (*C.spore_watch_t, error) {
	if builder == nil {
		return nil, fmt.Errorf("invalid watch argument: nil builder")
	}
	if watchContainsNUL(builder.Handle) || watchContainsNUL(builder.Capability) {
		return nil, fmt.Errorf("invalid watch argument: NUL in handle or capability")
	}
	handle := C.CString(builder.Handle)
	defer C.free(unsafe.Pointer(handle))
	var frame *C.spore_watch_t
	switch builder.Kind {
	case WatchAttach:
		capability := C.CString(builder.Capability)
		defer C.free(unsafe.Pointer(capability))
		frame = C.spore_watch_attach_create(capability, handle)
	case WatchDetach:
		frame = C.spore_watch_detach_create(handle)
	case WatchEmit:
		frame = C.spore_watch_emit_create(handle)
	case WatchEnd:
		frame = C.spore_watch_end_create(handle)
	default:
		return nil, fmt.Errorf("invalid watch kind: %d", builder.Kind)
	}
	if frame == nil {
		return nil, fmt.Errorf("invalid watch handle or capability")
	}

	for _, arg := range builder.Args {
		if !watchAddArg(frame, arg[0], arg[1]) {
			C.spore_watch_destroy(frame)
			return nil, fmt.Errorf("invalid watch argument %q", arg[0])
		}
	}
	for _, flag := range builder.Flags {
		if !watchAddFlag(frame, flag) {
			C.spore_watch_destroy(frame)
			return nil, fmt.Errorf("invalid watch flag %q", flag)
		}
	}
	return frame, nil
}

func watchAddArg(frame *C.spore_watch_t, key, value string) bool {
	if watchContainsNUL(key) || watchContainsNUL(value) {
		return false
	}
	ck, cv := C.CString(key), C.CString(value)
	defer C.free(unsafe.Pointer(ck))
	defer C.free(unsafe.Pointer(cv))
	return bool(C.spore_watch_add_arg(frame, ck, cv))
}

func watchAddFlag(frame *C.spore_watch_t, flag string) bool {
	if watchContainsNUL(flag) {
		return false
	}
	cf := C.CString(flag)
	defer C.free(unsafe.Pointer(cf))
	return bool(C.spore_watch_add_flag(frame, cf))
}

func WatchSerialize(builder *WatchBuilder) (string, error) {
	frame, err := newWatch(builder)
	if err != nil {
		return "", err
	}
	defer C.spore_watch_destroy(frame)
	C.spore_watch_serialize(frame)
	return C.GoString(C.spore_watch_get_serialized(frame)), nil
}

func WatchSend(client *Client, builder *WatchBuilder) error {
	frame, err := newWatch(builder)
	if err != nil {
		return err
	}
	defer C.spore_watch_destroy(frame)
	return watchResult(C.spore_watch_send(client, frame))
}

// Rebuild only the identity: the borrowed C frame has gone out of scope.
func watchAttachIdentity(handle, capability string) (*C.spore_watch_t, error) {
	return newWatch(&WatchBuilder{Kind: WatchAttach, Handle: handle, Capability: capability})
}

func WatchAccept(client *Client, handle, capability string) error {
	frame, err := watchAttachIdentity(handle, capability)
	if err != nil {
		return err
	}
	defer C.spore_watch_destroy(frame)
	return watchResult(C.spore_watch_accept(client, frame))
}

func WatchReject(client *Client, handle, capability, code, what string) error {
	if watchContainsNUL(code) || watchContainsNUL(what) {
		return fmt.Errorf("invalid watch rejection: NUL in code or description")
	}
	frame, err := watchAttachIdentity(handle, capability)
	if err != nil {
		return err
	}
	defer C.spore_watch_destroy(frame)
	cc, cw := C.CString(code), C.CString(what)
	defer C.free(unsafe.Pointer(cc))
	defer C.free(unsafe.Pointer(cw))
	return watchResult(C.spore_watch_reject(client, frame, cc, cw))
}
