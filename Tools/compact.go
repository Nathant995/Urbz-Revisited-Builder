package main

import (
	"crypto/sha256"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"os"
)

const sector int64 = 2048

// Keep the Xbox directory trees and every payload. Move extents into consecutive
// sectors and rewrite only sector pointers. No names become host paths.
func compact(src, dst string) error {
	in, e := os.Open(src)
	if e != nil {
		return e
	}
	defer in.Close()
	st, e := in.Stat()
	if e != nil {
		return e
	}
	volume := make([]byte, sector)
	base := int64(-1)
	for _, b := range []int64{0, 0x18300000} {
		if _, e = in.ReadAt(volume, b+32*sector); e == nil && string(volume[:20]) == "MICROSOFT*XBOX*MEDIA" && string(volume[2028:]) == "MICROSOFT*XBOX*MEDIA" {
			base = b
			break
		}
	}
	if base < 0 {
		return errors.New("Xbox partition not found")
	}
	out, e := os.OpenFile(dst, os.O_RDWR|os.O_CREATE|os.O_EXCL, 0600)
	if e != nil {
		return e
	}
	ok := false
	defer func() {
		out.Close()
		if !ok {
			os.Remove(dst)
		}
	}()
	type extent struct {
		offset, size, to int64
		hash             [32]byte
	}
	var files []extent
	seen := map[int64]bool{}
	next := int64(33)
	le := binary.LittleEndian
	var copyNode func([]byte, bool, int) error
	copyNode = func(r []byte, isDir bool, depth int) error {
		offset := base + int64(le.Uint32(r))*sector
		size := int64(le.Uint32(r[4:]))
		if size == 0 {
			le.PutUint32(r, 0)
			return nil
		}
		if depth > 32 || offset+size > st.Size() || next*sector > st.Size()+32*sector || len(files) > 100000 || len(seen) > 4096 {
			return errors.New("bad media extent")
		}
		to := next * sector
		le.PutUint32(r, uint32(next))
		next += (size + sector - 1) / sector
		if !isDir {
			if _, err := out.Seek(to, 0); err != nil {
				return err
			}
			h := sha256.New()
			if _, err := io.CopyN(io.MultiWriter(h, out), io.NewSectionReader(in, offset, size), size); err != nil {
				return err
			}
			files = append(files, extent{offset, size, to, [32]byte(h.Sum(nil))})
			return nil
		}
		if seen[offset] || size > 16<<20 {
			return errors.New("bad directory")
		}
		seen[offset] = true
		table := make([]byte, size)
		if _, err := in.ReadAt(table, offset); err != nil {
			return err
		}
		stack := []int{0}
		used := map[int]bool{}
		for len(stack) > 0 {
			i := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			if used[i] || i+14 > len(table) {
				return errors.New("cyclic or truncated directory")
			}
			used[i] = true
			row := table[i:]
			if le.Uint16(row) == 65535 {
				continue
			}
			if row[13] == 0 || 14+int(row[13]) > len(row) {
				return errors.New("invalid filename")
			}
			for _, j := range []int{0, 2} {
				if ptr := le.Uint16(row[j:]); ptr != 0 {
					stack = append(stack, int(ptr)*4)
				}
			}
			if err := copyNode(row[4:12], row[12]&16 != 0, depth+1); err != nil {
				return err
			}
		}
		_, err := out.WriteAt(table, to)
		return err
	}
	if e = copyNode(volume[20:28], true, 0); e != nil {
		return e
	}
	if _, e = out.WriteAt(volume, 32*sector); e != nil {
		return e
	}
	if e = out.Truncate(next * sector); e != nil {
		return e
	}
	for _, f := range files {
		h := sha256.New()
		if _, e = io.CopyN(h, io.NewSectionReader(out, f.to, f.size), f.size); e != nil {
			return e
		}
		if [32]byte(h.Sum(nil)) != f.hash {
			return fmt.Errorf("payload mismatch at %d", f.offset)
		}
	}
	if e = out.Close(); e != nil {
		return e
	}
	if e = inspect(dst); e != nil {
		return e
	}
	ok = true
	fmt.Printf("Verified %d nonempty payloads, compact Xbox image %d bytes\n", len(files), next*sector)
	return nil
}
