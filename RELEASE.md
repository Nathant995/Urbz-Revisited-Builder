# 0.9.8 Beta · Xbox display recovery

- A single package selects the graphics profile at launch. Xbox starts with 720p output, native rendering, SDR, post-AA off and shader disk cache off unless a recovery profile already exists. Windows retains fullscreen, Alt+Enter and saved scales through 8×.
- Xbox applies 5×–8× for the current session. A full quit restores the last saved lower scale. The log now distinguishes game frames from calls accepted by DXGI, skipped presents and missing frame targets.
- The default package version is `0.9.8.0`. Rebuild with the same signing certificate to update over either 0.9.7 recovery build. See [Updating](README.md#updating), [Graphics](README.md#graphics) and [Troubleshooting](README.md#troubleshooting).

## Maintainer notes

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

Run the display checks from an x64 Visual Studio Developer PowerShell prompt. These exercise shortcut repeats, menu row ordering, scale selection, failure recovery and changes made while the menu is open.

```powershell
New-Item -ItemType Directory -Force .local | Out-Null
cl /nologo /std:c++20 /EHsc /ISource Tests\display_options.cpp /Fo.local\display_options.obj /Fe.local\display_options.exe
if ($LASTEXITCODE -ne 0) { throw 'Display checks failed to compile' }
.\.local\display_options.exe
if ($LASTEXITCODE -ne 0) { throw 'Display checks failed' }
```

The GUI smoke test runs when a desktop is available. To exercise the integration, scan a valid image alongside a truncated file. Confirm the invalid selection disables Build. Do a compact build, then repeat offline with the source cache. Check for 64 game translation units, 248 host overrides and two district hints. Cached source changes should fail verification. No files should appear under GameDisc apart from the originals.

## Validation scope

The portable recompiler regenerated 68 output files byte-for-byte against the private M9.5 reference using its matching executable and pinned local sources. Synthetic images exercised both partition offsets and compact file preservation. The recovery build 0.9.7.1000 restored video on the tested Xbox at Native and 720p. The exact cause of the earlier black screen remains unconfirmed.

For 0.9.8, six C++ files were cross-compiled to Windows x64 objects. Portable checks exercised both profiles, controller input, settings persistence and simulated allocation failure. The combined package still needs a full MSVC build, signing and on-device validation. Xbox 5×–8× performance has not been measured.

## Device pass

- On Windows, hold Alt+Enter and check for a single toggle. Release and press again. Confirm Enter alone leaves the window alone. Resize, change focus and relaunch in each mode.
- Change **Display mode** with the D-pad. Check B cancels and Y applies. Toggle with Alt+Enter while the menu is open, then save another option. Confirm the shortcut still takes effect.
- On Xbox, check for `profile=Xbox recovery` in the log and confirm **Output buffer** appears first. Test a clean install and an upgrade from 0.9.7.1000. Confirm the existing recovery file loads and the original settings file remains untouched.
- Save 2×, then apply 5×. Check that suspend and resume retain 5×, while a full quit and relaunch restore 2×. Try higher settings separately. Check memory usage and compare frame time in the same scene. On Windows confirm 5×–8× remain saved after relaunch.
- Simulate a render target allocation failure above 4×. Expect the saved scale on Xbox and 4× on Windows. Check the log for the scale change and DXGI results.
- Check dashboard artwork, system splash, startup card, game menu and controller input on Windows and Xbox. Skip the opening movie when input becomes available.
- Hold LT and click the right stick. Set Balanced 1080p, press Y and relaunch. Check the saved setting. Use B to cancel a second change.
- Verify a save and reload. Back up saves before testing an update signed by the same publisher.
- Toggle the overlay with both stick clicks. Visit Central Station and Kicktail Park twice. Compare a fixed camera and a zoomed-out camera. Record cold and warm performance separately. Slow movies, first-entry stutter and zoomed-out frame drops remain known issues.
