// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package spore

import (
	"fmt"
	"runtime"

	sporec "github.com/sporeos-dev/spore-client-libs/spore_go/internal/spore_c"
	"github.com/sporeos-dev/spore-client-libs/spore_go/watch"
)

// SendWatch sends one watch frame. Attach replies arrive through OnResponse and
// are matched by the application using the handle. An ok reply leaves the watch active.
func (c *Client) SendWatch(builder *watch.Builder) error {
	err := sporec.WatchSend(c.h, builder.H())
	runtime.KeepAlive(c)
	return err
}

// AcceptWatch sends an ordinary ok response to an attach without ending the watch.
func (c *Client) AcceptWatch(attach *watch.Frame) error {
	if attach == nil || attach.Kind() != watch.KindAttach {
		return fmt.Errorf("watch reply requires an attach frame")
	}
	err := sporec.WatchAccept(c.h, attach.Handle(), attach.Capability())
	runtime.KeepAlive(c)
	return err
}

// RejectWatch sends an ordinary error response to an attach.
func (c *Client) RejectWatch(attach *watch.Frame, code, what string) error {
	if attach == nil || attach.Kind() != watch.KindAttach {
		return fmt.Errorf("watch reply requires an attach frame")
	}
	err := sporec.WatchReject(c.h, attach.Handle(), attach.Capability(), code, what)
	runtime.KeepAlive(c)
	return err
}

// OnWatchAttach receives provider-side attach requests. Watch handlers run on the
// listener, must not call SendRequestAndWait, and may keep the frame after returning.
func (c *Client) OnWatchAttach(fn func(*watch.Frame)) *Handler {
	return c.onWatch(sporec.WatchAttach, fn)
}

// OnWatchDetach receives provider-side requests to stop a watch.
func (c *Client) OnWatchDetach(fn func(*watch.Frame)) *Handler {
	return c.onWatch(sporec.WatchDetach, fn)
}

// OnWatchEmit receives caller-side events from an active watch.
func (c *Client) OnWatchEmit(fn func(*watch.Frame)) *Handler {
	return c.onWatch(sporec.WatchEmit, fn)
}

// OnWatchEnd receives the terminal event, which may carry arguments and flags.
func (c *Client) OnWatchEnd(fn func(*watch.Frame)) *Handler {
	return c.onWatch(sporec.WatchEnd, fn)
}

func (c *Client) onWatch(kind sporec.WatchKind, fn func(*watch.Frame)) *Handler {
	if fn == nil {
		return nil
	}
	h := sporec.ClientOnWatch(c.h, kind, func(_ *sporec.Client, frame sporec.WatchFrame) {
		fn(watch.FromC(frame))
	})
	runtime.KeepAlive(c)
	if h == nil {
		return nil
	}
	return &Handler{h: h}
}
