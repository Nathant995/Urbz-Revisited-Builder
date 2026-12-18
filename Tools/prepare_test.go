package main

import (
	"crypto/sha256"
	"fmt"
	"strings"
	"testing"
)

func TestPinnedSource(t *testing.T) {
	want := fmt.Sprintf("%x", sha256.Sum256([]byte("first\nsecond\n")))
	if _, err := readPinned(strings.NewReader("first\r\nsecond\r\n"), want); err != nil {
		t.Fatal(err)
	}
	if _, err := readPinned(strings.NewReader("first\nother\n"), want); err == nil {
		t.Fatal("accepted modified input")
	}
	if len(pins) != 7 || len(revision) != 40 {
		t.Fatal("check upstream inputs")
	}
}
