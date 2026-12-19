# Maintainer notes · 0.9.6

Use GITHUB-DESCRIPTION.txt for the repository's About field. The packager is based on the M9.5 UWP runtime, with the existing startup art, dashboard assets, menu, input and rendering settings. The build profile accepts one USA executable revision. Disc arrangement support does not add regions.

## Before making a repository public

1. Start with a fresh copy of this source ZIP. Never upload an existing private M-series folder or its Git history. Keep the dotfiles when extracting.
2. Review rights to publish the included artwork, logos, upstream components and local changes. The splash and tile retain the supplied imagery. Select a licence for contributions you control if you want to grant reuse rights. The existing notices are component-specific.
3. Review the staged files with `git diff --cached --name-only`. Keep only GameDisc/README.md under GameDisc. Exclude .local, Output, private generated game code, logs, keys and packages. Recompiler/zydis/src/Generated contains public decoder tables needed for the tool build. Preserve it.
4. Publish from reviewed source control. A clean `git archive --format=zip --output=../Urbz-Builder.zip HEAD` includes only committed files. Inspect that archive again. Ignoring a file does not remove it from Git history.
5. Verify a clean Windows build from the actual archive and run the device checks below before marking it stable. Do not attach the resulting APPX to a public release.

## Windows x64 packer

The 0.9.6 packaging fix includes one build tool, `Tools/Prebuilt/UwpPack.exe`. Its source lives under `Tools` and the Go licence is in `Tools/GO-LICENSE.txt`. This helper contains no game files. Changes to the Go sources require rebuilding the helper and updating its expected SHA-256 in `Build.ps1`. Keep the generated game executable and APPX out of Git.

To reproduce this helper with Go 1.24.2, start a fresh PowerShell window in the project directory and run the following.

```powershell
Push-Location .\Tools
$env:GOOS = 'windows'
$env:GOARCH = 'amd64'
$env:CGO_ENABLED = '0'
$env:GOTOOLCHAIN = 'local'
$env:GOWORK = 'off'
$env:GOPROXY = 'off'
go build -trimpath -buildvcs=false -o "$env:TEMP\UwpPack-check.exe" .
if ($LASTEXITCODE -ne 0) { throw 'Packer compilation failed' }
Get-FileHash "$env:TEMP\UwpPack-check.exe", .\Prebuilt\UwpPack.exe
Pop-Location
```

Compare both hashes. A newer Go toolchain may produce a different binary. The default build uses the bundled helper when present. To use an edited Go source tree, explicitly select `-BuildPackerFromSource`.

## Repeatable checks

From the project directory, run these in PowerShell. Tests use synthetic data and require no disc.

```powershell
python -I .\Tests\test_builder.py
Push-Location .\Tools
go test -buildvcs=false .
go vet -buildvcs=false .
Pop-Location
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -Scan
```

The GUI smoke test runs when a desktop is available. To exercise the integration, scan a valid image alongside a truncated file. Confirm the invalid selection disables Build. Do a compact build, then repeat offline with the source cache. Check for 64 game translation units, 248 host overrides and two district hints. Cached source changes should fail verification. No files should appear under GameDisc apart from the originals.

## Validation scope

The portable recompiler regenerated 68 output files byte-for-byte against the private M9.5 reference using its matching executable and pinned local sources. Synthetic images exercised both partition offsets and compact file preservation. The runtime sources and eight branding assets match the reference. The PowerShell orchestration was exercised on Linux with Windows-only steps simulated. Final MSVC linking, first-run network retrieval, signing, interactive Windows use and Xbox installation still need a device pass.

## Device pass

- Check dashboard artwork, system splash, startup card, game menu and controller input on Windows and Xbox. Skip the opening movie when input becomes available.
- Hold LT and click the right stick. Set Balanced 1080p, press Y and relaunch. Check the saved setting. Use B to cancel a second change.
- Verify a save and reload. Back up saves before testing an update signed by the same publisher.
- Toggle the overlay with both stick clicks. Visit Central Station and Kicktail Park twice. Compare a fixed camera and a zoomed-out camera. Record cold and warm performance separately. Slow movies, first-entry stutter and zoomed-out frame drops remain known issues.
