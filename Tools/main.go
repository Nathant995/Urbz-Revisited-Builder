package main

import (
	"archive/zip"
	"crypto/sha256"
	"debug/pe"
	"encoding/hex"
	"encoding/xml"
	"errors"
	"flag"
	"fmt"
	"io"
	"io/fs"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
)

type manifest struct {
	XMLName  xml.Name `xml:"http://schemas.microsoft.com/appx/manifest/foundation/windows10 Package"`
	Identity struct {
		Arch      string `xml:"ProcessorArchitecture,attr"`
		Name      string `xml:"Name,attr"`
		Publisher string `xml:"Publisher,attr"`
	} `xml:"Identity"`
	Families []struct {
		Name string `xml:"Name,attr"`
	} `xml:"Dependencies>TargetDeviceFamily"`
	Apps []struct {
		Exe      string `xml:"Executable,attr"`
		Entry    string `xml:"EntryPoint,attr"`
		Trust    string `xml:"TrustLevel,attr"`
		Behavior string `xml:"RuntimeBehavior,attr"`
	} `xml:"Applications>Application"`
}

func checkManifest(b []byte) (string, error) {
	var m manifest
	if e := xml.Unmarshal(b, &m); e != nil {
		return "", e
	}
	if m.Identity.Arch != "x64" || m.Identity.Name == "" || m.Identity.Publisher == "" || len(m.Apps) != 1 {
		return "", errors.New("need a single-app x64 manifest with name and publisher")
	}
	ok := false
	for _, f := range m.Families {
		if f.Name == "Windows.Universal" || f.Name == "Windows.Xbox" {
			ok = true
		}
	}
	if !ok {
		return "", errors.New("manifest must target Windows.Universal or Windows.Xbox")
	}
	a := m.Apps[0]
	if a.Entry == "" || a.Entry == "Windows.FullTrustApplication" || (a.Trust != "" && a.Trust != "appContainer") || (a.Behavior != "" && a.Behavior != "windowsApp") {
		return "", errors.New("expected a UWP AppContainer entry point")
	}
	p := strings.ReplaceAll(a.Exe, "\\", "/")
	if !fs.ValidPath(p) || strings.Contains(p, ":") || !strings.HasSuffix(strings.ToLower(p), ".exe") {
		return "", errors.New("bad executable path")
	}
	return filepath.FromSlash(p), nil
}
func checkPE(p string) error {
	f, e := pe.Open(p)
	if e != nil {
		return e
	}
	defer f.Close()
	h, ok := f.OptionalHeader.(*pe.OptionalHeader64)
	if !ok || f.Machine != pe.IMAGE_FILE_MACHINE_AMD64 || h.DllCharacteristics&0x1000 == 0 || h.Subsystem != 2 || f.Characteristics&0x2000 != 0 {
		return errors.New("expected x64 GUI executable with APPCONTAINER flag. Desktop EXEs cannot be converted by packaging")
	}
	return nil
}
func checkISO(p string) error {
	f, e := os.Open(p)
	if e != nil {
		return e
	}
	defer f.Close()
	const magic = "MICROSOFT*XBOX*MEDIA"
	b := make([]byte, 2048)
	for _, base := range []int64{0, 0x18300000} {
		if _, e = f.ReadAt(b, base+65536); e == nil && string(b[:20]) == magic && string(b[2028:]) == magic {
			return nil
		}
	}
	return errors.New("no matching Xbox volume descriptor at either supported partition offset")
}
func mapping(root, iso string) (string, error) {
	entries := []string{"[Files]"}
	seen := map[string]bool{}
	e := filepath.WalkDir(root, func(p string, d fs.DirEntry, e error) error {
		if e != nil {
			return e
		}
		if d.Type()&fs.ModeSymlink != 0 {
			return fmt.Errorf("linked path: %s", p)
		}
		if d.IsDir() {
			return nil
		}
		if !d.Type().IsRegular() {
			return fmt.Errorf("nonregular file: %s", p)
		}
		rel, e := filepath.Rel(root, p)
		if e != nil {
			return e
		}
		name := strings.ToLower(filepath.ToSlash(rel))
		if seen[name] || strings.ContainsAny(p, "\"\r\n") || strings.HasPrefix(name, ".git/") {
			return fmt.Errorf("duplicate or invalid path: %s", rel)
		}
		seen[name] = true
		switch filepath.Ext(name) {
		case ".pem", ".key", ".pfx", ".p12", ".iso", ".xbe", ".appx", ".msix":
			return fmt.Errorf("remove from staging: %s", rel)
		}
		switch name {
		case "appxsignature.p7x", "appxblockmap.xml", "[content_types].xml":
			return fmt.Errorf("already packaged: %s", rel)
		}
		entries = append(entries, `"`+p+`" "`+strings.ReplaceAll(filepath.ToSlash(rel), "/", "\\")+`"`)
		return nil
	})
	if e != nil {
		return "", e
	}
	if !seen["appxmanifest.xml"] {
		return "", errors.New("no AppxManifest.xml")
	}
	if strings.ContainsAny(iso, "\"\r\n") {
		return "", errors.New("invalid ISO name")
	}
	entries = append(entries, `"`+iso+`" "assets\disc.iso"`)
	return strings.Join(entries, "\r\n") + "\r\n", nil
}
func digest(r io.Reader) (string, error) {
	h := sha256.New()
	_, e := io.Copy(h, r)
	return hex.EncodeToString(h.Sum(nil)), e
}
func hashFile(p string) (string, error) {
	f, e := os.Open(p)
	if e != nil {
		return "", e
	}
	defer f.Close()
	return digest(f)
}
func verify(p, expected string) error {
	z, e := zip.OpenReader(p)
	if e != nil {
		return e
	}
	defer z.Close()
	required := map[string]bool{"appxmanifest.xml": false, "appxsignature.p7x": false, "appxblockmap.xml": false, "assets/disc.iso": false}
	for _, f := range z.File {
		n := strings.ToLower(strings.ReplaceAll(f.Name, "\\", "/"))
		if _, ok := required[n]; !ok {
			continue
		}
		if required[n] || f.UncompressedSize64 == 0 {
			return fmt.Errorf("empty or duplicate %s", n)
		}
		required[n] = true
		if n == "assets/disc.iso" {
			r, e := f.Open()
			if e != nil {
				return e
			}
			actual, e := digest(r)
			r.Close()
			if e != nil {
				return e
			}
			if actual != expected {
				return errors.New("packaged media hash mismatch")
			}
		}
	}
	for n, ok := range required {
		if !ok {
			return fmt.Errorf("missing %s", n)
		}
	}
	return nil
}
func run() error {
	compactOut := flag.String("compact-out", "", "write a standalone compact XISO, never overwrite")
	layout := flag.String("layout", "", "clean UWP layout directory")
	image := flag.String("iso", "", "local Xbox disc image")
	thumb := flag.String("thumbprint", "", "signing certificate thumbprint in CurrentUser/My")
	output := flag.String("out", "Xbox-x64.appx", "new APPX outside layout")
	check := flag.Bool("check", false, "validate inputs without creating a package")
	prep := flag.Bool("prepare", false, "prepare local inputs and generate MSVC sources")
	fetch := flag.Bool("fetch", false, "allow pinned HTTPS source downloads")
	local := flag.String("upstream", "", "locally supplied upstream source folder")
	compiler := flag.String("compiler", "", "local xbe_recomp executable")
	flag.Parse()
	if *prep {
		return prepare(*compiler, *fetch, *local)
	}
	if *image == "" || flag.NArg() != 0 {
		return errors.New("use -iso <image> with -check or -layout and -thumbprint")
	}
	iso, e := filepath.Abs(*image)
	if e != nil {
		return e
	}
	if e = inspect(iso); e != nil {
		return e
	}
	if *compactOut != "" {
		return compact(iso, *compactOut)
	}
	if *check && *layout == "" {
		return nil
	}
	if *layout == "" {
		return errors.New("missing -layout")
	}
	root, e := filepath.Abs(*layout)
	if e != nil {
		return e
	}
	b, e := os.ReadFile(filepath.Join(root, "AppxManifest.xml"))
	if e != nil {
		return e
	}
	exe, e := checkManifest(b)
	if e != nil {
		return e
	}
	m, e := mapping(root, iso)
	if e != nil {
		return e
	}
	if e = checkPE(filepath.Join(root, exe)); e != nil {
		return e
	}
	fmt.Println("Layout and executable passed structural checks")
	if *check {
		return nil
	}
	if _, e = hex.DecodeString(*thumb); e != nil || len(*thumb) != 40 {
		return errors.New("need 40 hex digits for -thumbprint")
	}
	out, e := filepath.Abs(*output)
	if e != nil {
		return e
	}
	if !strings.EqualFold(filepath.Ext(out), ".appx") {
		return errors.New("expected .appx output")
	}
	if rel, err := filepath.Rel(root, out); err == nil && filepath.IsLocal(rel) {
		return errors.New("output must be outside layout")
	}
	if _, e = os.Lstat(out); !os.IsNotExist(e) {
		return errors.New("choose a new output filename")
	}
	pack, e := exec.LookPath("MakeAppx.exe")
	if e != nil {
		return e
	}
	sign, e := exec.LookPath("SignTool.exe")
	if e != nil {
		return e
	}
	tmp, e := os.MkdirTemp(filepath.Dir(out), "uwp-")
	if e != nil {
		return e
	}
	defer os.RemoveAll(tmp)
	mapfile := filepath.Join(tmp, "files.txt")
	appx := filepath.Join(tmp, "build.appx")
	if e = os.WriteFile(mapfile, []byte("\ufeff"+m), 0600); e != nil {
		return e
	}
	expected, e := hashFile(iso)
	if e != nil {
		return e
	}
	for _, c := range []*exec.Cmd{exec.Command(pack, "pack", "/f", mapfile, "/p", appx, "/nc"), exec.Command(sign, "sign", "/s", "My", "/sha1", *thumb, "/fd", "SHA256", appx)} {
		c.Stdout = os.Stdout
		c.Stderr = os.Stderr
		if e = c.Run(); e != nil {
			return fmt.Errorf("%s: %w", c.Path, e)
		}
	}
	if e = verify(appx, expected); e != nil {
		return e
	}
	hash, e := hashFile(appx)
	if e != nil {
		return e
	}
	if e = os.Link(appx, out); e != nil {
		return fmt.Errorf("publish to a local NTFS directory: %w", e)
	}
	fmt.Println(out, "SHA256", hash)
	return nil
}
func main() {
	if e := run(); e != nil {
		fmt.Fprintln(os.Stderr, e)
		os.Exit(1)
	}
}
