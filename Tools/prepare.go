package main

import (
	"bytes"
	"crypto/sha256"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"time"
)

const expectedXBE = "366a440742e21b833fe8e1a5a782b58bee23c5c982797f23773d9c244fbb88b4"

func put(p string, b []byte) error {
	if old, e := os.ReadFile(p); e == nil && bytes.Equal(old, b) {
		return nil
	}
	if e := os.MkdirAll(filepath.Dir(p), 0700); e != nil {
		return e
	}
	return os.WriteFile(p, b, 0600)
}
func readPinned(r io.Reader, want string) ([]byte, error) {
	b, e := io.ReadAll(io.LimitReader(r, 512*1024+1))
	if e != nil {
		return nil, e
	}
	b = bytes.ReplaceAll(b, []byte("\r\n"), []byte("\n"))
	if len(b) > 512*1024 || fmt.Sprintf("%x", sha256.Sum256(b)) != want {
		return nil, errors.New("upstream SHA-256 mismatch")
	}
	return b, nil
}
func input(name, want, local string, fetch bool) ([]byte, error) {
	src := filepath.Join(".local", "upstream", name)
	if local != "" {
		src = filepath.Join(local, name)
	}
	f, e := os.Open(src)
	if e == nil {
		defer f.Close()
		return readPinned(f, want)
	}
	if !os.IsNotExist(e) || local != "" {
		return nil, e
	}
	if !fetch {
		return nil, errors.New("supply -Upstream or allow pinned downloads with -FetchUpstream")
	}
	cl := &http.Client{Timeout: 45 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return errors.New("redirect refused") }}
	r, e := cl.Get("https://raw.githubusercontent.com/abilliontokens/urbz-recomp/" + revision + "/" + name)
	if e != nil {
		return nil, e
	}
	defer r.Body.Close()
	if r.StatusCode != 200 {
		return nil, errors.New(r.Status)
	}
	b, e := readPinned(r.Body, want)
	if e != nil {
		return nil, e
	}
	return b, put(src, b)
}
func prepare(compiler string, fetch bool, local string) error {
	xbe := filepath.Join(".local", "default.xbe")
	sum, e := hashFile(xbe)
	if e != nil {
		return e
	}
	if sum != expectedXBE {
		return errors.New("XBE does not match this release")
	}
	for name, want := range pins {
		b, e := input(name, want, local, fetch)
		if e != nil {
			return fmt.Errorf("%s: %w", name, e)
		}
		target := filepath.Join(".local", "Title", strings.TrimPrefix(name, "src/"))
		if name == "config/game.toml" {
			target = filepath.Join(".local", name)
		}
		if name == "src/game/hooks.cpp" {
			b = bytes.ReplaceAll(b, []byte("base + name)"), []byte("base + ::mem::Offset(name))"))
		}
		if e = put(target, b); e != nil {
			return e
		}
	}
	temp, e := os.MkdirTemp(".local", "emit-")
	if e != nil {
		return e
	}
	defer os.RemoveAll(temp)
	exe, e := filepath.Abs(compiler)
	if e != nil {
		return e
	}
	cmd := exec.Command(exe, ".local/config/game.toml", xbe, temp, "--xdk", "Recompiler/xdk")
	cmd.Stdout = os.Stdout
	cmd.Stderr = os.Stderr
	if e = cmd.Run(); e != nil {
		return fmt.Errorf("recompiler: %w", e)
	}
	if e = convert(temp); e != nil {
		return e
	}
	return nil
}

func convert(src string) error {
	out := filepath.Join(".local", "Generated")
	header, e := os.ReadFile(filepath.Join(src, "image_symbols.h"))
	if e != nil {
		return e
	}
	// Resolve actual names from the local recompiler and the selected title hooks.
	exclude := map[string]bool{}
	for _, s := range strings.Fields("BinkWait D3D_InitDefaultState D3D_InternalAddRef D3D_InternalRelease D3D_DeferredTextureState D3D_Device D3D_DirtyFlags D3D_IndexData D3D_RenderState D3D_SimpleRenderStateEncode D3D_Streams D3D_pDevice DSound_StreamVtable DSound_StreamVtable2 XPP_GamepadType XPP_MemoryUnitType") {
		exclude[s] = true
	}
	over := map[string]bool{}
	for _, m := range regexp.MustCompile("#define SYM_([A-Za-z0-9_]+) ([0-9A-F]{8})").FindAllStringSubmatch(string(header), -1) {
		if !exclude[m[1]] {
			over["sub_"+m[2]] = true
		}
	}
	for _, name := range []string{"cheats.cpp", "hooks.cpp", "hud_state.cpp"} {
		b, e := os.ReadFile(filepath.Join(".local", "Title", "game", name))
		if e != nil {
			return e
		}
		for _, m := range regexp.MustCompile("X86_FUNC\\((sub_[0-9A-F]{8})\\)").FindAllStringSubmatch(string(b), -1) {
			over[m[1]] = true
		}
	}
	weak := regexp.MustCompile("X86_WEAK_FUNC\\((sub_[0-9A-F]{8}), (__imp__sub_[0-9A-F]{8})\\)")
	fix := strings.NewReplacer("__atomic_thread_fence(__ATOMIC_SEQ_CST)", "std::atomic_thread_fence(std::memory_order_seq_cst)", "__atomic_exchange_n", "portable::exchange", "__atomic_compare_exchange_n", "portable::compare", ", false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)", ")", ", __ATOMIC_SEQ_CST)", ")", "__builtin_ctz", "std::countr_zero", "__builtin_bswap32", "portable::swap32")
	seen := map[string]bool{}
	replaced, hints := 0, 0
	invalid := false
	names := []string{"image_symbols.h", "x86_recomp_shared.h", "x86_func_mapping.cpp", "x86_recomp_stats.txt"}
	for i := 0; i < 64; i++ {
		names = append(names, fmt.Sprintf("x86_recomp.%d.cpp", i))
	}
	for _, name := range names {
		b, e := os.ReadFile(filepath.Join(src, name))
		if e != nil {
			return e
		}
		s := strings.ReplaceAll(string(b), "\r\n", "\n")
		if name == "x86_recomp_shared.h" {
			s = "#include \"core/portable.h\"\n" + s
		}
		if strings.HasSuffix(name, ".cpp") {
			s = weak.ReplaceAllStringFunc(s, func(text string) string {
				m := weak.FindStringSubmatch(text)
				if seen[m[1]] || m[2] != "__imp__"+m[1] {
					invalid = true
				}
				seen[m[1]] = true
				if over[m[1]] {
					replaced++
					return "// Host override: " + m[1]
				}
				return "X86_FUNC(" + m[1] + ") { " + m[2] + "(ctx, base); }"
			})
			s = fix.Replace(s)
			if invalid || strings.Contains(s, "__atomic") || strings.Contains(s, "__builtin") || strings.Contains(s, "X86_WEAK_FUNC") {
				return fmt.Errorf("unexpected generator output in %s", name)
			}
			// Place the M95 read-only hints after the two lot writes, independent of file partition.
			for _, reg := range []string{"esi", "edx"} {
				mark := "\t{ uint32_t ea = (uint32_t)(0x35AB28u); X86_MEM32(ea) = (uint32_t)(ctx." + reg + "); }"
				if strings.Contains(s, mark) {
					hints += strings.Count(s, mark)
					s = "#include \"kernel/disc.h\"\n" + strings.ReplaceAll(s, mark, mark+"\n\t// Observe the requested lot without changing title state.\n\tif (auto* disc = kernel::MountedDisc()) disc->HintDistrict(ctx."+reg+");")
				}
			}
		}
		if e = put(filepath.Join(out, name), []byte(s)); e != nil {
			return e
		}
	}
	if len(seen) != 16047 || replaced != 248 || hints != 2 {
		return fmt.Errorf("unsupported output: %d wrappers, %d overrides, %d district hints", len(seen), replaced, hints)
	}
	fmt.Println("Verified 64 generated units, 248 host overrides and two district hints")
	return nil
}
