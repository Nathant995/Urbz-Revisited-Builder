package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"os"
	"strings"
)

func inspect(p string) error {
	f, e := os.Open(p)
	if e != nil {
		return e
	}
	defer f.Close()
	st, e := f.Stat()
	if e != nil {
		return e
	}
	le := binary.LittleEndian
	for _, base := range []int64{0, 0x18300000} {
		b := make([]byte, 2048)
		const sig = "MICROSOFT*XBOX*MEDIA"
		if _, e = f.ReadAt(b, base+65536); e != nil || string(b[:20]) != sig || string(b[2028:]) != sig {
			continue
		}
		if base == 0 {
			fmt.Println("Xbox partition at offset 0 (XISO)")
		} else {
			fmt.Println("Xbox partition after DVD area at 0x18300000 (whole disc)")
		}
		offset := base + int64(le.Uint32(b[20:]))*2048
		size := int(le.Uint32(b[24:]))
		if size < 14 || size > 16<<20 || offset+int64(size) > st.Size() {
			return errors.New("Xbox root table invalid or truncated")
		}
		table := make([]byte, size)
		if _, e = f.ReadAt(table, offset); e != nil {
			return e
		}
		stack := []int{0}
		seen := map[int]bool{}
		found := false
		for len(stack) > 0 {
			i := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			if i+14 > size || seen[i] {
				return errors.New("invalid or circular directory reference")
			}
			seen[i] = true
			r := table[i:]
			if le.Uint16(r) == 65535 {
				continue
			}
			for _, j := range []int{0, 2} {
				if v := le.Uint16(r[j:]); v != 0 {
					stack = append(stack, int(v)*4)
				}
			}
			n := int(r[13])
			if n == 0 || 14+n > len(r) {
				return errors.New("invalid root filename")
			}
			name := string(r[14 : 14+n])
			if r[12]&16 != 0 || !strings.EqualFold(name, "default.xbe") {
				continue
			}
			pos := base + int64(le.Uint32(r[4:]))*2048
			count := int64(le.Uint32(r[8:]))
			if count < 4 || pos+count > st.Size() {
				return errors.New("default.xbe entry points outside image or is truncated")
			}
			var h [4]byte
			if _, e = f.ReadAt(h[:], pos); e != nil || string(h[:]) != "XBEH" {
				return errors.New("default.xbe entry found but XBE header missing")
			}
			fmt.Printf("default.xbe found (%d bytes), XBEH header confirmed\n", count)
			found = true
		}
		if !found {
			return errors.New("Xbox root readable but no default.xbe entry found")
		}
		return nil
	}
	return errors.New("no Xbox partition detected at either SDK offset. Check the original ISO file, not the mounted DVD drive. This does not rule out other formats")
}
