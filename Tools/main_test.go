package main

import (
	"archive/zip"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func must(t *testing.T, e error) {
	t.Helper()
	if e != nil {
		t.Fatal(e)
	}
}
func TestVolumes(t *testing.T) {
	for _, base := range []int64{0, 0x18300000} {
		f, e := os.CreateTemp(t.TempDir(), "volume")
		must(t, e)
		b := make([]byte, 2048)
		copy(b, "MICROSOFT*XBOX*MEDIA")
		_, e = f.WriteAt(b, base+65536)
		must(t, e)
		if checkISO(f.Name()) == nil {
			t.Fatal("accepted missing second signature")
		}
		copy(b[2028:], "MICROSOFT*XBOX*MEDIA")
		_, e = f.WriteAt(b, base+65536)
		must(t, e)
		must(t, f.Close())
		must(t, checkISO(f.Name()))
	}
}
func TestManifest(t *testing.T) {
	m := `<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"><Identity Name="Example" Publisher="CN=Example" ProcessorArchitecture="x64"/><Dependencies><TargetDeviceFamily Name="Windows.Universal"/></Dependencies><Applications><Application Executable="Example.exe" EntryPoint="Example.App"/></Applications></Package>`
	_, e := checkManifest([]byte(m))
	must(t, e)
	for k, v := range map[string]string{"Example.App": "Windows.FullTrustApplication", "x64": "arm64", "Windows.Universal": "Windows.Desktop", "Example.exe": "../Example.exe"} {
		if _, e = checkManifest([]byte(strings.ReplaceAll(m, k, v))); e == nil {
			t.Fatal(v)
		}
	}
}
func TestRejectDesktop(t *testing.T) {
	binary, e := os.Executable()
	must(t, e)
	if checkPE(binary) == nil {
		t.Fatal("accepted desktop binary")
	}
}
func TestLayout(t *testing.T) {
	d := t.TempDir()
	must(t, os.WriteFile(filepath.Join(d, "AppxManifest.xml"), []byte("x"), 0600))
	m, e := mapping(d, "disc image.iso")
	must(t, e)
	if !strings.Contains(m, `"disc image.iso" "assets\disc.iso"`) {
		t.Fatal(m)
	}
	must(t, os.WriteFile(filepath.Join(d, "secret.PFX"), []byte("x"), 0600))
	if _, e = mapping(d, "x"); e == nil {
		t.Fatal("accepted key")
	}
}
func TestVerify(t *testing.T) {
	f, e := os.CreateTemp(t.TempDir(), "zip")
	must(t, e)
	z := zip.NewWriter(f)
	for _, n := range []string{"AppxManifest.xml", "AppxBlockMap.xml", "AppxSignature.p7x", "assets/disc.iso"} {
		w, e := z.Create(n)
		must(t, e)
		_, e = w.Write([]byte("fixture"))
		must(t, e)
	}
	must(t, z.Close())
	must(t, f.Close())
	hash, e := digest(strings.NewReader("fixture"))
	must(t, e)
	must(t, verify(f.Name(), hash))
	if verify(f.Name(), "bad") == nil {
		t.Fatal("missed corrupt media")
	}
}
func TestRoot(t *testing.T) {
	for _, base := range []int64{0, 0x18300000} {
		f, e := os.CreateTemp(t.TempDir(), "media")
		must(t, e)
		put := func(pos int64, b []byte) { _, e := f.WriteAt(b, base+pos); must(t, e) }
		v := make([]byte, 2048)
		copy(v, "MICROSOFT*XBOX*MEDIA")
		copy(v[2028:], "MICROSOFT*XBOX*MEDIA")
		v[20] = 33
		v[24] = 64
		put(65536, v)
		r := make([]byte, 64)
		r[2] = 8
		r[13] = 1
		r[14] = 'a'
		r[36] = 34
		r[40] = 4
		r[45] = 11
		copy(r[46:], "DEFAULT.XBE")
		put(33*2048, r)
		put(34*2048, []byte("XBEH"))
		must(t, inspect(f.Name()))
		put(34*2048, []byte("FAIL"))
		if inspect(f.Name()) == nil {
			t.Fatal("bad header accepted")
		}
		r[34] = 8
		r[44] = 16
		put(33*2048, r)
		if inspect(f.Name()) == nil {
			t.Fatal("cycle accepted")
		}
		r[34] = 0
		put(33*2048, r)
		if inspect(f.Name()) == nil {
			t.Fatal("directory accepted as executable")
		}
		must(t, f.Close())
	}
}

func TestCompact(t *testing.T) {
	for _, base := range []int64{0, 0x18300000} {
		d := t.TempDir()
		src := filepath.Join(d, "whole.iso")
		dst := filepath.Join(d, "game.iso")
		f, e := os.Create(src)
		must(t, e)
		put := func(n int64, data []byte) { _, e := f.WriteAt(data, base+n*2048); must(t, e) }
		v := make([]byte, 2048)
		copy(v, "MICROSOFT*XBOX*MEDIA")
		copy(v[2028:], "MICROSOFT*XBOX*MEDIA")
		v[20] = 99
		v[24] = 64
		put(32, v)
		r := make([]byte, 64)
		r[2] = 8
		r[4] = 102
		r[8] = 4
		r[13] = 11
		copy(r[14:], "default.xbe")
		r[36] = 88
		r[40] = 32
		r[44] = 16
		r[45] = 4
		copy(r[46:], "DATA")
		put(99, r)
		child := make([]byte, 32)
		child[4] = 90
		child[8] = 5
		child[13] = 1
		child[14] = 'a'
		put(88, child)
		put(102, []byte("XBEH"))
		put(90, []byte("hello"))
		must(t, f.Close())
		must(t, compact(src, dst))
		must(t, inspect(dst))
		if compact(src, dst) == nil {
			t.Fatal("overwrote output")
		}
		b, e := os.ReadFile(dst)
		must(t, e)
		if len(b) != 37*2048 || string(b[36*2048:36*2048+5]) != "hello" || b[33*2048+36] != 35 || b[35*2048+4] != 36 {
			t.Fatal("wrong extents")
		}
	}
}
