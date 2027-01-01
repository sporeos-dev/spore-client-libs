// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

package main

import (
	"fmt"
	"log"
	"sync/atomic"

	spore "github.com/sporeos-dev/spore-client-libs/spore_go"
	"github.com/sporeos-dev/spore-client-libs/spore_go/request"
)

const (
	nodeID          = "com.example.template.go"
	stateKey        = "greeting"
	defaultGreeting = "Hello from Go"
)

func loadGreeting(client *spore.Client) (string, error) {
	load := request.New("dev.sporeos.SPORE.state.retrieve", "template-go-load").
		WithArg("key", stateKey)
	reply, rejected, err := client.SendRequestAndWait(load)
	if err != nil {
		return "", fmt.Errorf("retrieve greeting: %w", err)
	}
	if rejected != nil {
		return "", fmt.Errorf("retrieve greeting: %s: %s", rejected.Code(), rejected.What())
	}
	if !reply.Flag("ok") {
		return "", fmt.Errorf("retrieve greeting: expected an ok reply")
	}
	if !reply.Flag("empty") {
		if text, ok := reply.Arg("body"); ok {
			return text, nil
		}
		return "", fmt.Errorf("retrieve greeting: missing body")
	}

	save := request.New("dev.sporeos.SPORE.state.persist", "template-go-save").
		WithArg("key", stateKey).
		WithArg("body", defaultGreeting)
	reply, rejected, err = client.SendRequestAndWait(save)
	if err != nil {
		return "", fmt.Errorf("persist greeting: %w", err)
	}
	if rejected != nil {
		return "", fmt.Errorf("persist greeting: %s: %s", rejected.Code(), rejected.What())
	}
	if !reply.Flag("ok") {
		return "", fmt.Errorf("persist greeting: expected an ok reply")
	}
	return defaultGreeting, nil
}

func run() error {
	client := spore.New(nodeID)
	if client == nil {
		return fmt.Errorf("could not create client")
	}
	if err := client.Connect(); err != nil {
		return err
	}
	defer client.Disconnect()

	var greeting atomic.Pointer[string]
	client.WithReady(func(c *spore.Client) error {
		// The ready callback may wait for replies without blocking the listener.
		text, err := loadGreeting(c)
		if err != nil {
			log.Print(err)
			return err
		}
		greeting.Store(&text)
		return nil
	})
	client.OnRequest(func(r *request.Request) {
		text := greeting.Load()
		if text == nil {
			if err := client.SendResponseError(r.Error("NotReady.Template", "greeting not loaded")); err != nil {
				log.Print(err)
			}
			return
		}
		if err := client.SendResponse(r.Response().WithArg("text", *text)); err != nil {
			log.Print(err)
		}
	})

	if err := client.Listen(); err != nil {
		return err
	}
	if greeting.Load() == nil {
		return fmt.Errorf("greeting not loaded")
	}
	return nil
}

func main() {
	if err := run(); err != nil {
		log.Fatal(err)
	}
}
