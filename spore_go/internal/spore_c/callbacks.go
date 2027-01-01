// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package sporec

/*
#cgo CFLAGS: -I../../../spore_c/include
#include "spore_c.h"

// defined in bridges.c
extern spore_handler_t* registerRequestHandler(spore_client_t* c);
extern spore_handler_t* registerGuardHandler(spore_client_t* c);
extern spore_handler_t* registerMutateHandler(spore_client_t* c);
extern spore_handler_t* registerResponseHandler(spore_client_t* c);
extern spore_handler_t* registerStreamHandler(spore_client_t* c);
extern spore_handler_t* registerStreamOpenHandler(spore_client_t* c);
extern spore_handler_t* registerStreamCloseHandler(spore_client_t* c);
extern spore_handler_t* registerWatchHandler(spore_client_t* c, spore_watch_kind_t kind);
extern spore_handler_t* registerWitnessHandler(spore_client_t* c);
extern spore_handler_t* registerPublishHandler(spore_client_t* c);
extern spore_handler_t* registerParseErrorHandler(spore_client_t* c);
extern void setReadyHandler(spore_client_t* c);
*/
import "C"
import (
	"sync"
	"unsafe"
)

type RequestHandler func(c *Client, r *Request)
type ResponseHandler func(c *Client, r *Response, e *ResponseError)
type StreamHandler func(c *Client, handle, command, field, text, raw string)
type WatchHandler func(c *Client, frame WatchFrame)
type WitnessHandler func(c *Client, w *Witness)
type PublishHandler func(c *Client, p *Publish)
type ParseErrorHandler func(c *Client, code, what, raw string)
type ReadyHandler func(c *Client) bool
type handlerType uint8

const (
	requestHandlerType handlerType = iota
	responseHandlerType
	streamHandlerType
	streamOpenHandlerType
	streamCloseHandlerType
	witnessHandlerType
	publishHandlerType
	parseErrorHandlerType
	watchHandlerType
	guardHandlerType
	mutateHandlerType
)

type Handler struct {
	client    *Client
	type_     handlerType
	id        uint64
	watchKind WatchKind
}

type watchHandlerKey struct {
	client uintptr
	kind   WatchKind
}

var (
	handlersMu    sync.Mutex
	nextHandlerID uint64

	requestHandlers     = make(map[uintptr]map[uint64]RequestHandler)
	guardHandlers       = make(map[uintptr]map[uint64]RequestHandler)
	mutateHandlers      = make(map[uintptr]map[uint64]RequestHandler)
	responseHandlers    = make(map[uintptr]map[uint64]ResponseHandler)
	streamHandlers      = make(map[uintptr]map[uint64]StreamHandler)
	streamOpenHandlers  = make(map[uintptr]map[uint64]StreamHandler)
	streamCloseHandlers = make(map[uintptr]map[uint64]StreamHandler)
	witnessHandlers     = make(map[uintptr]map[uint64]WitnessHandler)
	publishHandlers     = make(map[uintptr]map[uint64]PublishHandler)
	parseErrorHandlers  = make(map[uintptr]map[uint64]ParseErrorHandler)
	readyHandlers       = make(map[uintptr]ReadyHandler)
	watchHandlers       = make(map[watchHandlerKey]map[uint64]WatchHandler)

	requestBridges     = make(map[uintptr]*C.spore_handler_t)
	guardBridges       = make(map[uintptr]*C.spore_handler_t)
	mutateBridges      = make(map[uintptr]*C.spore_handler_t)
	responseBridges    = make(map[uintptr]*C.spore_handler_t)
	streamBridges      = make(map[uintptr]*C.spore_handler_t)
	streamOpenBridges  = make(map[uintptr]*C.spore_handler_t)
	streamCloseBridges = make(map[uintptr]*C.spore_handler_t)
	witnessBridges     = make(map[uintptr]*C.spore_handler_t)
	publishBridges     = make(map[uintptr]*C.spore_handler_t)
	parseErrorBridges  = make(map[uintptr]*C.spore_handler_t)
	watchBridges       = make(map[watchHandlerKey]*C.spore_handler_t)
)

func key(c *Client) uintptr { return uintptr(unsafe.Pointer(c)) }

func nextID() uint64 {
	nextHandlerID++
	return nextHandlerID
}

//export goRequestBridge
func goRequestBridge(c *C.spore_client_t, r *C.spore_request_t) {
	dispatchRequest(c, r, requestHandlers)
}

//export goGuardBridge
func goGuardBridge(c *C.spore_client_t, r *C.spore_request_t) {
	dispatchRequest(c, r, guardHandlers)
}

//export goMutateBridge
func goMutateBridge(c *C.spore_client_t, r *C.spore_request_t) {
	dispatchRequest(c, r, mutateHandlers)
}

func dispatchRequest(c *Client, r *Request, registrations map[uintptr]map[uint64]RequestHandler) {
	handlersMu.Lock()
	handlers := make([]RequestHandler, 0, len(registrations[key(c)]))
	for _, fn := range registrations[key(c)] {
		handlers = append(handlers, fn)
	}
	handlersMu.Unlock()
	for _, fn := range handlers {
		fn(c, r)
	}
}

//export goResponseBridge
func goResponseBridge(c *C.spore_client_t, r *C.spore_response_t, e *C.spore_response_error_t) {
	handlersMu.Lock()
	handlers := make([]ResponseHandler, 0, len(responseHandlers[key(c)]))
	for _, fn := range responseHandlers[key(c)] {
		handlers = append(handlers, fn)
	}
	handlersMu.Unlock()
	for _, fn := range handlers {
		fn(c, r, e)
	}
}

//export goStreamBridge
func goStreamBridge(c *C.spore_client_t, stream *C.spore_stream_t) {
	dispatchStreamEvent(c, stream, streamHandlers)
}

//export goStreamOpenBridge
func goStreamOpenBridge(c *C.spore_client_t, stream *C.spore_stream_t) {
	dispatchStreamEvent(c, stream, streamOpenHandlers)
}

//export goStreamCloseBridge
func goStreamCloseBridge(c *C.spore_client_t, stream *C.spore_stream_t) {
	dispatchStreamEvent(c, stream, streamCloseHandlers)
}

func dispatchStreamEvent(c *Client, stream *Stream, registrations map[uintptr]map[uint64]StreamHandler) {
	handle := C.GoString(C.spore_stream_get_handle(stream))
	command := C.GoString(C.spore_stream_get_command(stream))
	field := C.GoString(C.spore_stream_get_field(stream))
	text := getRaw(func(size *C.size_t) *C.char { return C.spore_stream_get_text(stream, size) })
	raw := C.GoString(C.spore_stream_get_raw(stream))
	dispatchStream(c, registrations, handle, command, field, text, raw)
}

func dispatchStream(c *Client, registrations map[uintptr]map[uint64]StreamHandler, handle, command, field, text, raw string) {
	handlersMu.Lock()
	handlers := make([]StreamHandler, 0, len(registrations[key(c)]))
	for _, fn := range registrations[key(c)] {
		handlers = append(handlers, fn)
	}
	handlersMu.Unlock()
	for _, fn := range handlers {
		fn(c, handle, command, field, text, raw)
	}
}

//export goWatchBridge
func goWatchBridge(c *C.spore_client_t, frame *C.spore_watch_t) {
	kind := WatchKind(C.spore_watch_get_kind(frame))
	k := watchHandlerKey{key(c), kind}
	handlersMu.Lock()
	handlers := make([]WatchHandler, 0, len(watchHandlers[k]))
	for _, fn := range watchHandlers[k] {
		handlers = append(handlers, fn)
	}
	handlersMu.Unlock()
	if len(handlers) == 0 {
		return
	}
	snapshot := copyWatchFrame(frame, kind)
	for _, fn := range handlers {
		fn(c, snapshot)
	}
}

//export goWitnessBridge
func goWitnessBridge(c *C.spore_client_t, w *C.spore_witness_t) {
	handlersMu.Lock()
	handlers := make([]WitnessHandler, 0, len(witnessHandlers[key(c)]))
	for _, fn := range witnessHandlers[key(c)] {
		handlers = append(handlers, fn)
	}
	handlersMu.Unlock()
	for _, fn := range handlers {
		fn(c, w)
	}
}

//export goPublishBridge
func goPublishBridge(c *C.spore_client_t, p *C.spore_publish_t) {
	handlersMu.Lock()
	handlers := make([]PublishHandler, 0, len(publishHandlers[key(c)]))
	for _, fn := range publishHandlers[key(c)] {
		handlers = append(handlers, fn)
	}
	handlersMu.Unlock()
	for _, fn := range handlers {
		fn(c, p)
	}
}

//export goParseErrorBridge
func goParseErrorBridge(c *C.spore_client_t, code *C.char, what *C.char, raw *C.char) {
	handlersMu.Lock()
	handlers := make([]ParseErrorHandler, 0, len(parseErrorHandlers[key(c)]))
	for _, fn := range parseErrorHandlers[key(c)] {
		handlers = append(handlers, fn)
	}
	handlersMu.Unlock()
	for _, fn := range handlers {
		fn(c, C.GoString(code), C.GoString(what), C.GoString(raw))
	}
}

func ClientOnRequest(c *Client, fn RequestHandler) *Handler {
	return clientOnRequest(c, fn, requestHandlerType, requestHandlers, requestBridges,
		func(c *Client) *C.spore_handler_t { return C.registerRequestHandler(c) })
}

func ClientOnGuard(c *Client, fn RequestHandler) *Handler {
	return clientOnRequest(c, fn, guardHandlerType, guardHandlers, guardBridges,
		func(c *Client) *C.spore_handler_t { return C.registerGuardHandler(c) })
}

func ClientOnMutate(c *Client, fn RequestHandler) *Handler {
	return clientOnRequest(c, fn, mutateHandlerType, mutateHandlers, mutateBridges,
		func(c *Client) *C.spore_handler_t { return C.registerMutateHandler(c) })
}

func clientOnRequest(c *Client, fn RequestHandler, kind handlerType,
	registrations map[uintptr]map[uint64]RequestHandler, bridges map[uintptr]*C.spore_handler_t,
	register func(*Client) *C.spore_handler_t) *Handler {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	clientKey := key(c)
	if registrations[clientKey] == nil {
		bridge := register(c)
		if bridge == nil {
			return nil
		}
		bridges[clientKey] = bridge
		registrations[clientKey] = make(map[uint64]RequestHandler)
	}
	id := nextID()
	registrations[clientKey][id] = fn
	return &Handler{client: c, type_: kind, id: id}
}

func ClientOnResponse(c *Client, fn ResponseHandler) *Handler {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	clientKey := key(c)
	if responseHandlers[clientKey] == nil {
		responseHandlers[clientKey] = make(map[uint64]ResponseHandler)
		responseBridges[clientKey] = C.registerResponseHandler(c)
	}
	id := nextID()
	responseHandlers[clientKey][id] = fn
	return &Handler{client: c, type_: responseHandlerType, id: id}
}

func ClientOnStream(c *Client, fn StreamHandler) *Handler {
	return clientOnStream(c, fn, streamHandlerType, streamHandlers, streamBridges,
		func(c *Client) *C.spore_handler_t { return C.registerStreamHandler(c) })
}

func ClientOnStreamOpen(c *Client, fn StreamHandler) *Handler {
	return clientOnStream(c, fn, streamOpenHandlerType, streamOpenHandlers, streamOpenBridges,
		func(c *Client) *C.spore_handler_t { return C.registerStreamOpenHandler(c) })
}

func ClientOnStreamClose(c *Client, fn StreamHandler) *Handler {
	return clientOnStream(c, fn, streamCloseHandlerType, streamCloseHandlers, streamCloseBridges,
		func(c *Client) *C.spore_handler_t { return C.registerStreamCloseHandler(c) })
}

func clientOnStream(c *Client, fn StreamHandler, kind handlerType, registrations map[uintptr]map[uint64]StreamHandler,
	bridges map[uintptr]*C.spore_handler_t, register func(*Client) *C.spore_handler_t) *Handler {
	if c == nil || fn == nil {
		return nil
	}
	handlersMu.Lock()
	defer handlersMu.Unlock()
	clientKey := key(c)
	if registrations[clientKey] == nil {
		bridge := register(c)
		if bridge == nil {
			return nil
		}
		registrations[clientKey] = make(map[uint64]StreamHandler)
		bridges[clientKey] = bridge
	}
	id := nextID()
	registrations[clientKey][id] = fn
	return &Handler{client: c, type_: kind, id: id}
}

func ClientOnWatch(c *Client, kind WatchKind, fn WatchHandler) *Handler {
	if c == nil || fn == nil {
		return nil
	}
	k := watchHandlerKey{key(c), kind}
	handlersMu.Lock()
	defer handlersMu.Unlock()
	if watchHandlers[k] == nil {
		bridge := C.registerWatchHandler(c, C.spore_watch_kind_t(kind))
		if bridge == nil {
			return nil
		}
		watchHandlers[k] = make(map[uint64]WatchHandler)
		watchBridges[k] = bridge
	}
	id := nextID()
	watchHandlers[k][id] = fn
	return &Handler{client: c, type_: watchHandlerType, id: id, watchKind: kind}
}

func ClientOnWitness(c *Client, fn WitnessHandler) *Handler {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	clientKey := key(c)
	if witnessHandlers[clientKey] == nil {
		witnessHandlers[clientKey] = make(map[uint64]WitnessHandler)
		witnessBridges[clientKey] = C.registerWitnessHandler(c)
	}
	id := nextID()
	witnessHandlers[clientKey][id] = fn
	return &Handler{client: c, type_: witnessHandlerType, id: id}
}

func ClientOnPublish(c *Client, fn PublishHandler) *Handler {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	clientKey := key(c)
	if publishHandlers[clientKey] == nil {
		publishHandlers[clientKey] = make(map[uint64]PublishHandler)
		publishBridges[clientKey] = C.registerPublishHandler(c)
	}
	id := nextID()
	publishHandlers[clientKey][id] = fn
	return &Handler{client: c, type_: publishHandlerType, id: id}
}

//export goReadyBridge
func goReadyBridge(c *C.spore_client_t) C.bool {
	handlersMu.Lock()
	fn := readyHandlers[key(c)]
	handlersMu.Unlock()
	if fn == nil {
		return true
	}
	return C.bool(fn(c))
}

func ClientSetReady(c *Client, fn ReadyHandler) {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	readyHandlers[key(c)] = fn
	C.setReadyHandler(c)
}

func ClientOnParseError(c *Client, fn ParseErrorHandler) *Handler {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	clientKey := key(c)
	if parseErrorHandlers[clientKey] == nil {
		parseErrorHandlers[clientKey] = make(map[uint64]ParseErrorHandler)
		parseErrorBridges[clientKey] = C.registerParseErrorHandler(c)
	}
	id := nextID()
	parseErrorHandlers[clientKey][id] = fn
	return &Handler{client: c, type_: parseErrorHandlerType, id: id}
}

func ClientOffHandler(c *Client, h *Handler) {
	if h == nil || h.client != c {
		return
	}

	handlersMu.Lock()
	defer handlersMu.Unlock()
	clientKey := key(c)
	switch h.type_ {
	case requestHandlerType, guardHandlerType, mutateHandlerType:
		registrations, bridges := requestHandlers, requestBridges
		if h.type_ == guardHandlerType {
			registrations, bridges = guardHandlers, guardBridges
		} else if h.type_ == mutateHandlerType {
			registrations, bridges = mutateHandlers, mutateBridges
		}
		handlers, ok := registrations[clientKey]
		if !ok {
			break
		}
		delete(handlers, h.id)
		if len(handlers) == 0 {
			C.spore_client_unregister_handler(c, bridges[clientKey])
			delete(registrations, clientKey)
			delete(bridges, clientKey)
		}
	case responseHandlerType:
		handlers, ok := responseHandlers[clientKey]
		if !ok {
			break
		}
		delete(handlers, h.id)
		if len(handlers) == 0 {
			C.spore_client_unregister_handler(c, responseBridges[clientKey])
			delete(responseHandlers, clientKey)
			delete(responseBridges, clientKey)
		}
	case streamHandlerType, streamOpenHandlerType, streamCloseHandlerType:
		registrations, bridges := streamHandlers, streamBridges
		if h.type_ == streamOpenHandlerType {
			registrations, bridges = streamOpenHandlers, streamOpenBridges
		} else if h.type_ == streamCloseHandlerType {
			registrations, bridges = streamCloseHandlers, streamCloseBridges
		}
		handlers, ok := registrations[clientKey]
		if !ok {
			break
		}
		delete(handlers, h.id)
		if len(handlers) == 0 {
			C.spore_client_unregister_handler(c, bridges[clientKey])
			delete(registrations, clientKey)
			delete(bridges, clientKey)
		}
	case watchHandlerType:
		k := watchHandlerKey{clientKey, h.watchKind}
		if handlers := watchHandlers[k]; handlers != nil {
			delete(handlers, h.id)
			if len(handlers) == 0 {
				C.spore_client_unregister_handler(c, watchBridges[k])
				delete(watchHandlers, k)
				delete(watchBridges, k)
			}
		}
	case witnessHandlerType:
		handlers, ok := witnessHandlers[clientKey]
		if !ok {
			break
		}
		delete(handlers, h.id)
		if len(handlers) == 0 {
			C.spore_client_unregister_handler(c, witnessBridges[clientKey])
			delete(witnessHandlers, clientKey)
			delete(witnessBridges, clientKey)
		}
	case publishHandlerType:
		handlers, ok := publishHandlers[clientKey]
		if !ok {
			break
		}
		delete(handlers, h.id)
		if len(handlers) == 0 {
			C.spore_client_unregister_handler(c, publishBridges[clientKey])
			delete(publishHandlers, clientKey)
			delete(publishBridges, clientKey)
		}
	case parseErrorHandlerType:
		handlers, ok := parseErrorHandlers[clientKey]
		if !ok {
			break
		}
		delete(handlers, h.id)
		if len(handlers) == 0 {
			C.spore_client_unregister_handler(c, parseErrorBridges[clientKey])
			delete(parseErrorHandlers, clientKey)
			delete(parseErrorBridges, clientKey)
		}
	}
	h.client = nil
}

func clearClientHandlers(c *Client) {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	clientKey := key(c)
	delete(requestHandlers, clientKey)
	delete(guardHandlers, clientKey)
	delete(mutateHandlers, clientKey)
	delete(responseHandlers, clientKey)
	delete(streamHandlers, clientKey)
	delete(streamOpenHandlers, clientKey)
	delete(streamCloseHandlers, clientKey)
	delete(witnessHandlers, clientKey)
	delete(publishHandlers, clientKey)
	delete(parseErrorHandlers, clientKey)
	delete(readyHandlers, clientKey)
	delete(requestBridges, clientKey)
	delete(guardBridges, clientKey)
	delete(mutateBridges, clientKey)
	delete(responseBridges, clientKey)
	delete(streamBridges, clientKey)
	delete(streamOpenBridges, clientKey)
	delete(streamCloseBridges, clientKey)
	delete(witnessBridges, clientKey)
	delete(publishBridges, clientKey)
	delete(parseErrorBridges, clientKey)
	for _, kind := range [...]WatchKind{WatchAttach, WatchDetach, WatchEmit, WatchEnd} {
		k := watchHandlerKey{clientKey, kind}
		delete(watchHandlers, k)
		delete(watchBridges, k)
	}
}
