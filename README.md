# Urbz Revisited Builder

**0.9.8 · Windows x64 and Xbox Developer Mode · Beta**

> [!IMPORTANT]
> **Xbox requires at least 10 GB of Dev Storage for Urbz Revisited.** Increase the default **5 GB** allocation before installing. In **Dev Home**, press **Menu** on the controller and select **Manage dev storage**. [Xbox setup](#xbox-installation)

![Urbz Revisited Xbox Edition, developed by Nath](Package/Brand/Splash.png)

Urbz Revisited is an unofficial UWP port of *The Urbz: Sims in the City* for Windows and Xbox. Build it on a Windows PC using your own US retail disc image for the original Xbox. The same signed APPX runs on Windows, Xbox One and Xbox Series X|S in Developer Mode.

**New in 0.9.8** — The same APPX now selects separate graphics settings for Xbox and Windows. Xbox uses the recovery settings that restored video in our console test. Windows keeps **Alt+Enter** and saved fullscreen preferences. [See graphics options](#graphics).

**Skip the opening cinematic for now.** Playback is slow on both platforms. Once the game starts, hold **LT** and click the **right stick** to open the graphics menu.

[Supported disc](#supported-disc) · [Build requirements](#build-requirements) · [Build](#build) · [Updating](#updating) · [Xbox installation](#xbox-installation) · [Windows installation](#windows-installation) · [Controls](#controls) · [Known issues](#known-issues) · [Troubleshooting](#troubleshooting)

## Supported disc

This release supports the **US retail Xbox version** with title ID `45410060` and the executable listed below. Other regions, revisions and platforms are unsupported.

| Image | Xbox partition |
| --- | --- |
| Full disc ISO | `0x18300000` |
| Xbox-only XISO (`.iso` or `.xiso`) | `0x0` |

If Windows Explorer only shows DVD video files, leave the image intact. The builder reads the Xbox partition directly. It accepts one file per disc. Extracted folders, split images and compressed archives won't work.

<details>
<summary>Check the executable revision</summary>

These hashes identify `default.xbe` inside the image. Full disc and compact images have different whole-file hashes.

| Field | Expected value |
| --- | --- |
| Size | 3,035,136 bytes |
| SHA-1 | `5712b6a3e2eaaacfcae228cf6154ade499a0033c` |
| SHA-256 | `366a440742e21b833fe8e1a5a782b58bee23c5c982797f23773d9c244fbb88b4` |

The scanner checks the executable, directory bounds and the presence of data and movies. The reference disc contains 23 data files and 18 movies. A matching executable alone can't verify every asset.

</details>

## Build requirements

Build on a **64-bit Windows 10 PC (build 19041 or later) or Windows 11**. Allow about **30 GB of free PC space** in addition to your disc image. You'll need an XInput controller to play on Windows.

- [Visual Studio 2022](https://visualstudio.microsoft.com/vs/older-downloads/) with Desktop development with C++, MSVC v143 x64, C++ UWP tools for v143 and C++/WinRT.
- Windows SDK with MakeAppx, SignTool and the retail x64 UWP VCLibs framework.
- Windows PowerShell 5.1 x64 and [CMake 3.25 or later](https://cmake.org/download/). Add CMake to PATH, then reopen PowerShell.
- The Windows x64 packer is included. You only need [Go 1.24.2 or later](https://go.dev/dl/) if you want to rebuild the packer from source.
- [Python 3.10 or later](https://www.python.org/downloads/windows/) with Tcl/Tk if you want the graphical launcher. The PowerShell build works without Python.

## Build

Download **Code → Download ZIP** or clone the repository. Extract the project to a short local path such as `C:\Urbz`. Copy your disc image into **GameDisc**.

### Graphical launcher

1. Run **Launch-GUI.cmd** and click **Rescan**.
2. Select the image marked **USA XBE match**. Leave **Offline** unchecked on the first build.
3. Click **Build APPX**. When the build finishes, click **Open Output** and open the latest `Release-0.9.8.N` folder.

### PowerShell

Run these commands from the project folder in a regular Windows PowerShell window. The first lists the available images. The second builds the game if there's only one image in `GameDisc`.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -Scan
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1
```

If you have several images, use the exact filename from the scan.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -ISO 'My Urbz.iso'
```

<details>
<summary>PowerShell build options</summary>

| Option | Purpose |
| --- | --- |
| `-CheckPacker` | Check the packaging tool without building or reading your disc. |
| `-BuildPackerFromSource` | Compile the packer in `Tools` using Go 1.24.2 or newer. |
| `-WholeDisc` | Keep the original image and sector layout. |
| `-Offline` | Use the source files cached in `.local/upstream` by a previous online build. |
| `-Upstream 'D:\src\urbz-recomp'` | Use a local checkout of the pinned upstream revision. |
| `-Framework 'D:\SDK\Microsoft.VCLibs.x64.14.00.appx'` | Specify the retail x64 UWP dependency if SDK detection fails. |
| `-Thumbprint '…'` | Use an existing code signing certificate in `CurrentUser\My`. Use the same signer when updating. |
| `-Version 0.9.8.1` | Override the version. By default the builder increments the fourth number using existing output folders. |

</details>

Both methods use the same build script. It checks the bundled packer against a SHA-256 hash before use. On the first run it downloads seven source files from a fixed upstream revision, verifies their hashes and recompiles the Xbox executable as C++. It then builds and signs the package locally. Your disc stays on your PC.

**Compact mode** is the default. It removes the DVD video partition and padding while keeping all Xbox game files, including the movies. For the original disc layout, we recommend a full ISO with **Keep whole disc** checked, or `-WholeDisc` in PowerShell. A full image can exceed 7.8 GB.

You'll find `XboxHost.appx`, `Publisher.cer`, the `Dependencies` folder and `SHA256SUMS.txt` in the new release folder under `Output`. Keep the APPX private. It contains your game.

## Updating

1. Back up your saves from `LocalState\hdd`. Leave the existing installation in place.
2. Extract the latest source ZIP into a fresh folder. Copy your disc image into `GameDisc` and rebuild using the same signing certificate. The package identity and save location are unchanged.
3. Install the new APPX over the previous version using the steps for your platform. If you have already installed a 0.9.8 build, choose a higher revision with `-Version` or retain your previous release folders in `Output` so the builder can increment it.

If you installed Xbox recovery 0.9.7.1000 or 0.9.7.1100, the default 0.9.8.0 package has a higher version. It uses your existing recovery settings and saves. You can leave the earlier `settings.toml` file in place.

## Xbox installation

### Allocate Dev Storage first

1. Start your Xbox One or Xbox Series X|S in **Developer Mode** and open **Dev Home**.
2. Press the **Menu** button (☰) on your controller and choose **Manage dev storage**.
3. Increase the allocation from the default **5 GB** to **10 GB or more**. Apply the change and restart the console if prompted. If you've already allocated at least 10 GB, leave it as it is.

Dev Storage is the space reserved for Developer Mode. Free space shown on the retail dashboard doesn't tell you how much of that allocation is available. If you have other development apps installed or chose **Keep whole disc**, you may need more than 10 GB.

### Install the APPX

1. In Dev Home, enable remote access for **Xbox Device Portal**. Connect the PC and Xbox to the same trusted network.
2. On your PC, open the address shown in Dev Home. Sign in and open the app installation page.
3. Select `XboxHost.appx` from the release folder. Add `Dependencies\Microsoft.VCLibs.x64.14.00.appx` if the console needs the x64 framework.
4. Start the installation. Once **Urbz Revisited** appears in the installed apps list, launch it from Dev Home.

**Upload reached 100% but the game is missing?** Check the portal's installation result. The progress bar can finish before installation completes. Check available Dev Storage first, then the x64 dependency and any existing package with a different publisher or version. Back up saves before removing an older installation.

[Microsoft's Xbox deployment guide](https://learn.microsoft.com/en-us/windows/uwp/apps-for-xbox/development-options)

## Windows installation

1. Open PowerShell in the release folder. Check that the public certificate thumbprint matches the **Local signer thumbprint** printed during your build. Only trust your own certificate.

   ```powershell
   $cert = [Security.Cryptography.X509Certificates.X509Certificate2]::new((Resolve-Path .\Publisher.cer).Path)
   $cert.Thumbprint
   Get-Item -LiteralPath ("Cert:\CurrentUser\My\" + $cert.Thumbprint) | Format-List Subject,Thumbprint,HasPrivateKey
   ```

2. If Windows doesn't already trust your self-signed certificate, open PowerShell **as administrator** in the same folder and run this command once. Use **Trusted People**. Never import this certificate into Trusted Root.

   ```powershell
   Import-Certificate -FilePath .\Publisher.cer -CertStoreLocation Cert:\LocalMachine\TrustedPeople
   ```

3. Return to your regular PowerShell window and install the APPX. Omit `-DependencyPath` and its value if you already have a newer version of the matching x64 framework.

   ```powershell
   Add-AppxPackage -Path .\XboxHost.appx -DependencyPath .\Dependencies\Microsoft.VCLibs.x64.14.00.appx
   ```

4. Connect your controller and launch **Urbz Revisited** from Start.

Keep the signing certificate for updates. Use the same publisher and a higher package version. A different publisher can create a separate installation with its own saves. Back up `LocalState` before changing publisher or uninstalling.

[Microsoft's package signing guide](https://learn.microsoft.com/en-us/windows/msix/package/signing-package-overview)

### Windows fullscreen

Press **Alt+Enter** while the game has focus. Press it again to return to a window. Holding the keys down toggles once. Windows remembers the last mode the game successfully applied.

With a controller, hold **LT** and click the **right stick**. On the first row, **Display mode**, use D-pad left or right to choose **Windowed** or **Fullscreen**. Press **Y** to apply or **B** to discard the edit. Alt+Enter applies immediately, even with the menu open. Xbox manages its own display mode and skips this row.

## Controls

| Action | Input (controller 1 or keyboard) |
| --- | --- |
| Toggle fullscreen on Windows | **Alt+Enter** |
| Open Graphics & Display | Hold **LT** and click the **right stick** |
| Select a setting | D-pad up or down |
| Change a value | D-pad left or right |
| Save and apply | **Y** |
| Cancel changes | **B** |
| Toggle the performance overlay | Click both sticks together |

## Graphics

On a fresh Xbox profile, the game starts at **720p output and Native internal resolution** with HDR, post-processing anti-aliasing and the shader disk cache off. Check that the picture is stable before increasing the scale. Output resolution and internal rendering scale are separate settings.

| Platform | Settings file under LocalState | What happens at 5×–8× |
| --- | --- | --- |
| Windows | `settings.toml` | The scale is saved. Alt+Enter switches display mode. |
| Xbox | `settings.xbox-recovery.toml` | The scale lasts until you fully quit. Relaunching restores your last Legacy or 1×–4× choice. |

Xbox saves other graphics changes normally. Suspending and resuming keeps the current session running. Both platforms keep game saves in `LocalState\hdd`.

### Quality presets

| Preset | Output | Internal scale | Anti-aliasing | Sharpening | Anisotropic filtering |
| --- | --- | --- | --- | --- | --- |
| Performance | 1080p | Native | FXAA | 10% | 4× |
| Balanced 1080p | 1080p | 2× native | SMAA 1x | 25% | 8× |
| Balanced 4K | 2160p | 2× native | SMAA 1x | 30% | 8× |
| Ultra 4K | 2160p | 4× native | SMAA 1x | 20% | 16× |

### Internal resolution

Open **Graphics & Display**, highlight **Internal resolution**, then press D-pad left or right to cycle through **Legacy**, **Native** and **2×** through **8× Native**. Press **Y** to apply. From Legacy, one press left selects 8×. Selecting a quality preset afterwards replaces your manual scale.

At 8×, a 640 × 480 render target becomes 5120 × 3840 before scaling to your output. That is four times as many pixels as 4×. **Output buffer** still controls the final image size independently. Fullscreen works at every scale.

On Xbox, **5×–8× are experimental**. Try 5× first and compare the same scene before going higher. If a large render target fails to allocate, the renderer attempts to restore the previous saved scale on Xbox or 4× on Windows. Lower the scale manually if performance drops.

The menu also covers VSync, frame limiting, HDR, aspect ratio and experimental ultrawide support. Restart after changing aspect ratio if the picture looks wrong.

## Known issues

- **Cinematics** can run slowly on both platforms. Skip the opening movie as soon as the game accepts input. Changing the disc layout won't fix playback.
- **Central Station and Kicktail Park** can stutter for a few seconds on entry. The runtime remembers recent district reads during a session. The **Shader disk cache** can reuse supported shaders and pipeline data between launches. Leave it off for the first Xbox test.
- **Zoomed-out views** dropped to 20–30 FPS in some areas during testing. The performance overlay lets you compare presets in the same scene.

## Troubleshooting

### Xbox plays audio but the screen stays black

1. Fully quit Urbz Revisited and relaunch. This clears a temporary high scale. If you are on the original 0.9.7 build, follow [Updating](#updating) to install 0.9.8.
2. If the issue persists, save a copy of the newest log from **Xbox Device Portal → File Explorer → LocalState → logs** before another launch. Back up `LocalState\hdd` and leave it in place.
3. With the game closed, move `settings.xbox-recovery.toml` and `settings.xbox-recovery.toml.previous`, if present, to a backup folder. Relaunch to restore the initial Xbox graphics defaults.
4. If you still hear audio without a picture, report your console model, the last scale selected, whether the splash appeared and the last 40 log lines. Remove personal paths and keep game files private.

### Fullscreen or 8× is missing

Check that you installed the rebuilt 0.9.8 APPX. Updating the builder alone leaves the installed game unchanged. On Windows, focus the game window before pressing Alt+Enter. If the shortcut is intercepted, use **Display mode** in the graphics menu. For 8× use **Internal resolution**, since the **Ultra 4K** preset still selects 4×.

### “The term 'go.exe' is not recognized” after the disc check

If the log says **Reference XBE matches**, your disc passed. Older copies of the builder stopped here because they needed Go to compile the packaging tool.

1. Close the launcher. Download the [current ZIP](https://github.com/Nathant995/Urbz-Revisited-Builder/archive/refs/heads/main.zip) and extract it. Keep **Build.ps1** and **Tools/Prebuilt** together in the same release. Follow [Updating](#updating) to rebuild the game.
2. Open PowerShell in the folder containing `Build.ps1` and run the check below. It doesn't touch the ISO.

   ```powershell
   powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -CheckPacker
   ```

3. When you see **Verified bundled Windows x64 packer**, reopen **Launch-GUI.cmd**, select your image and click **Build APPX**.

**Still seeing the error?** Check that you're running the updated launcher from the right folder and that `Tools\Prebuilt\UwpPack.exe` is present. If verification fails, replace the files from a fresh download or rebuild the helper from source. Keep security checks enabled.

**Building from source?** Install the [Windows x64 Go MSI](https://go.dev/dl/), then close the launcher and open a new PowerShell window. Run `go version` and check for Go 1.24.2 or newer. If Windows can't find Go, add the folder containing `go.exe` (usually `C:\Program Files\Go\bin`) to your user PATH and reopen PowerShell. Test the source build with the command below.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -CheckPacker -BuildPackerFromSource
```

### Warning C4297 in generated C++ files

During **step 4 of 6**, Visual Studio may repeatedly report `warning C4297` (“function assumed not to throw an exception but does”) in `.local\Generated\x86_recomp.*.cpp`. **These warnings are expected in this build.** You can ignore them and let compilation continue.

If compilation fails, the builder stops and reports the failed step. Check the log for the first compiler or linker **error** above the stop message.

### Other build errors

| Symptom | Check |
| --- | --- |
| No images found | Place a regular `.iso` or `.xiso` directly in `GameDisc`. The scanner skips links and subfolders. |
| Hash mismatch | Check the disc revision or the pinned upstream checkout. Keep hash verification enabled. |
| MSB8020 | Install both the desktop and UWP C++ tools for v143 in Visual Studio 2022. |
| Build failed | Include the build stage and first compiler or linker error in your report. Remove personal paths. |

Logs are in `LocalState\logs` and saves are in `LocalState\hdd`. Use `Measure-M95.ps1` to read performance logs. Keep disc images, game files, signing keys and private builds out of issue reports.

## Project notes

Urbz Revisited adapts [urbz-recomp](https://github.com/abilliontokens/urbz-recomp) and [XboxXBERecomp](https://github.com/abilliontokens/XboxXBERecomp) for UWP. The M9.5 runtime includes Direct3D 12 rendering, controller support, background disc reads and texture reuse. The repository includes the dashboard tile and startup artwork. No game data is supplied.

The recompiler reproduced all 68 generated files from the M9.5 reference build. The public builder still needs a complete Windows build, signing and on-device test. This project is independent of EA, Maxis and Microsoft.

[Credits and licences](LICENSE.md) · [Security](SECURITY.md) · [Release checks](RELEASE.md)
