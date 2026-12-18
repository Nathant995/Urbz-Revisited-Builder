# Urbz Revisited Builder

![Urbz Revisited Xbox Edition, developed by Nath](Package/Brand/Splash.png)

**Bring your own original Xbox USA retail disc image and build The Urbz: Sims in the City for Windows and Xbox Developer Mode.** This unofficial project turns a matching ISO or XISO into a locally signed x64 UWP package. Build once on a Windows PC, then install the same APPX on either system.

**Builder 0.9.6** · **M9.5 runtime** · **Experimental source release** · **Controller required**

[Disc compatibility](#which-disc-works) · [PC setup](#set-up-the-build-pc-once) · [GUI](#build-with-buttons) · [PowerShell](#build-with-powershell) · [Windows](#install-and-run-on-windows) · [Xbox](#install-and-run-on-xbox)

> [!IMPORTANT]
> **Skip the opening cinematic for now** as soon as the game accepts input. It can play very slowly on both systems. The short Urbz Revisited startup card before it is intentional. Compact mode preserves the game movies.
>
> **Open graphics settings** by holding **LT** and clicking the **right stick** on controller 1. On Windows, use an XInput-compatible controller.

## What this project does

Urbz Revisited brings the [urbz-recomp](https://github.com/abilliontokens/urbz-recomp) project to Microsoft's Universal Windows Platform using [XboxXBERecomp](https://github.com/abilliontokens/XboxXBERecomp). It adds a UWP application host, Direct3D 12 presentation, controller support, local storage and a packaging workflow for Xbox Developer Mode and Windows.

The original game still supplies its own logic, districts, dialogue, music, textures and movies. The builder reads the executable from your image and translates it into C++ on your PC. It compiles that code together with the runtime, prepares the media and signs an APPX using your local certificate. The dashboard tile, splash and in-game graphics menu are included in the project.

This release targets one original Xbox executable revision. The repository contains the builder and runtime source. You supply your own disc image and install the development tools below. No prebuilt game, extracted Xbox executable, saved games or signing key is distributed here.

## First build in four steps

1. Download **Code → Download ZIP** on GitHub or clone the repository. Extract it to a short local path and complete the [one-time setup](#set-up-the-build-pc-once).
2. Copy your own image into **GameDisc**. You can leave the filename unchanged.
3. Open **Launch-GUI.cmd**, click **Rescan**, select a matching image and click **Build APPX**. PowerShell users can run **Build.ps1** directly.
4. Open **Output** and follow the install instructions for [Windows](#install-and-run-on-windows) or [Xbox](#install-and-run-on-xbox).

The first build downloads seven source files from a fixed upstream revision and verifies their SHA-256 hashes. Your disc stays on your PC. Further builds can reuse the cached source files offline.

## Controller shortcuts

| Action | Controller 1 |
| --- | --- |
| Open Graphics & Display | Hold **LT** and click the **right stick** |
| Choose an option | D-pad up or down |
| Change the selected value | D-pad left or right |
| Apply and save | **Y** |
| Discard unsaved changes | **B** |
| Toggle the performance overlay during play | Click both sticks together |

## Choosing a graphics preset

Start with **Balanced 1080p** on Xbox. If the frame rate dips when you zoom out, try **Performance** while looking at the same scene. The output buffer and internal rendering scale are separate settings. A 2160p output does not guarantee native 4K rendering or a particular frame rate.

| Preset | Output | Internal scale | Anti-aliasing | Sharpening | Anisotropic filtering |
| --- | --- | --- | --- | --- | --- |
| Performance | 1080p | Native | FXAA | 10% | 4× |
| Balanced 1080p | 1080p | 2× native | SMAA 1x | 25% | 8× |
| Balanced 4K | 2160p | 2× native | SMAA 1x | 30% | 8× |
| Ultra 4K | 2160p | 4× native | SMAA 1x | 20% | 16× |

Use **Manual** to tune individual options. The menu also includes VSync, a frame cap, aspect ratio, experimental ultrawide support, HDR controls and shader disk caching. HDR availability depends on the device and display. Restart after changing aspect ratio if the view looks incorrect.

## Performance and known issues

- **District transitions** can stutter for the first few seconds, particularly at Central Station and Kicktail Park. The disc reader fetches upcoming blocks in the background. It also learns which blocks a district requested so it can prepare them on a return visit during the same session.
- **Shader and pipeline caches** can reduce repeated compilation work. Leave Shader disk cache enabled for reuse across launches. Driver support determines whether pipeline data can be reused.
- **Texture reuse** reduces repeated GPU allocations. Large, zoomed-out views can still drop to 20–30 FPS in demanding locations, as reported during playtesting. Those figures are observations from earlier builds, not a benchmark for every device.
- **Movie playback** remains a separate issue. The streaming changes do not repair cinematic decoding. Skip the intro for now.

The portable recompiler reproduced all 68 generated files from the M9.5 reference build. The new public workflow still needs a complete Windows build, signing and on-device test. See [release checks](RELEASE.md) for the test scope.

## Which disc works?

| Input | Compatibility |
| --- | --- |
| Original Xbox USA retail, title ID `45410060`, matching executable below | Supported build profile |
| Whole-disc `.iso` with Xbox partition at `0x18300000` | Recognised |
| Xbox-only XISO at offset zero, named `.iso` or `.xiso` | Recognised when the same executable and game files are present |
| Other revisions, regions, modified executables or other games | Unsupported |
| PS2, GameCube, handheld, archives, extracted folders or split images | Unsupported |

The scanner reads the Xbox partition directly. Windows Explorer may show only the DVD video files. Leave the image intact. A file extension or region label alone does not identify a revision.

- `default.xbe` size is **3,035,136 bytes**.
- SHA-1 is `5712b6a3e2eaaacfcae228cf6154ade499a0033c`.
- SHA-256 is `366a440742e21b833fe8e1a5a782b58bee23c5c982797f23773d9c244fbb88b4`.

The scanner checks directory ranges, nonempty DATA and movies folders and the executable hashes. Our reference image listed 23 data files and 18 movies. A match does not authenticate every asset. Use an intact, trusted dump of your own disc.

## Set up the build PC once

1. Use a 64-bit Windows 10 build 19041 or newer, or Windows 11, and Windows PowerShell 5.1 x64. Build on a PC for either destination. Use a controller to play on both.
2. In [Visual Studio 2022](https://visualstudio.microsoft.com/vs/older-downloads/) install desktop C++, MSVC v143 x64, C++ UWP tools for v143, C++/WinRT, and a Windows SDK with MakeAppx, SignTool and the retail x64 UWP VCLibs framework. The desktop recompiler and the UWP runtime use separate CMake builds.
3. Put [CMake 3.25 or later](https://cmake.org/download/) and [Go 1.24.2 or later](https://go.dev/dl/) on PATH. Reopen the terminal after installing. The graphical launcher also needs [Python 3.10 or later](https://www.python.org/downloads/windows/) with Tcl/Tk. No pip packages are needed.
4. Extract the source ZIP to a short local NTFS path such as `C:\Urbz`. Allow room for the disc, several working copies and C++ object files. Start with about 30 GB free beyond the input disc. Avoid synced folders.
5. Put your image directly in **GameDisc**. You can keep several there. Do not mount, unpack or rename a different format.

## Build with buttons

1. Double-click **Launch-GUI.cmd**. Use **Open GameDisc** to add images and **Rescan** after copying finishes.
2. Choose a row with a USA XBE match. The build button stays disabled for invalid images. Leave **Offline** off for the first build.
3. Click **Build APPX**. The first build compiles the tools, generates the game code from your disc, compiles the UWP app, prepares the media and signs the result locally. Watch the six stages in the log.
4. Click **Open Output** and open the newest `Release-0.9.6.N` folder. Keep its contents private.

Compact mode is the default. It preserves Xbox file contents and removes DVD padding and the video partition. Choose **Keep whole disc** if you need the original sector positions. A whole image can exceed 7.8 GB and may be difficult to deploy. Switching layouts does not fix video decoding.

## Build with PowerShell

From the extracted folder, run the following in an ordinary, non-elevated Windows PowerShell window. Review the scripts first. The execution policy switch applies to the new process only.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -Scan
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1
```

If several discs are listed, specify the exact filename shown. For example, if the file is named `My Urbz.iso`, use the following command.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -ISO 'My Urbz.iso'
```

| Option | When to use it |
| --- | --- |
| `-WholeDisc` | Preserve the original image byte for byte. |
| `-Offline` | Require previously cached input sources. The initial online build populates `.local/upstream`. |
| `-Upstream 'D:\src\urbz-recomp'` | Use an existing checkout of the pinned revision in place of downloads. |
| `-Framework 'D:\SDK\Microsoft.VCLibs.x64.14.00.appx'` | Select the retail x64 UWP dependency if SDK discovery fails. |
| `-Thumbprint '…'` | Select your own existing code signing certificate in CurrentUser\\My. Use your previous certificate when updating an earlier private build. |
| `-Version 0.9.6.1` | Set a higher version explicitly. Default builds increment the fourth number using existing output folders. |

## Install and run on Windows

1. Open PowerShell in your new release folder. Confirm the public certificate thumbprint matches the **Local signer thumbprint** from your build. Only trust a certificate you generated and control.

   ```powershell
   $cert = [Security.Cryptography.X509Certificates.X509Certificate2]::new((Resolve-Path .\Publisher.cer).Path)
   $cert.Thumbprint
   Get-Item -LiteralPath ("Cert:\CurrentUser\My\" + $cert.Thumbprint) | Format-List Subject,Thumbprint,HasPrivateKey
   ```

2. If the matching self-signed certificate needs trust, run only this step from an elevated PowerShell window in that same folder after verifying the thumbprint. This adds the signer to the computer's **Trusted People** store. Never import an unknown certificate or put it in Trusted Root.

   ```powershell
   Import-Certificate -FilePath .\Publisher.cer -CertStoreLocation Cert:\LocalMachine\TrustedPeople
   ```

3. Back in your ordinary window, install the package. If a newer matching x64 framework is already installed, omit the dependency argument.

   ```powershell
   Add-AppxPackage -Path .\XboxHost.appx -DependencyPath .\Dependencies\Microsoft.VCLibs.x64.14.00.appx
   ```

4. Connect an XInput controller and launch **Urbz Revisited** from Start. Keep your signer for future updates. Back up the app's LocalState before changing publisher or uninstalling.

## Install and run on Xbox

1. Start an Xbox One or Xbox Series console in **Developer Mode**. Open Dev Home and enable remote access for Device Portal on your trusted local network.
2. On the PC open the portal address shown by your console, sign in and open the app installation page.
3. Choose **XboxHost.appx** from the new release folder. Add **Dependencies/Microsoft.VCLibs.x64.14.00.appx** as the x64 dependency if needed. Start installation and wait for the installed app list to show the title. An upload at 100% alone does not confirm installation.
4. Launch **Urbz Revisited** in Dev Home. If installation fails, check the portal error, storage space, dependency architecture and existing publisher/version. Try compact mode for large uploads. Back up saves before removing an existing app.

See Microsoft's [Xbox deployment options](https://learn.microsoft.com/en-us/windows/uwp/apps-for-xbox/development-options) and [package signing guidance](https://learn.microsoft.com/en-us/windows/msix/package/signing-package-overview).

## Troubleshooting and sharing

- A blank list means no regular top-level image was found. Copy the actual file into GameDisc. Links and subfolders are skipped.
- A hash mismatch means the selected executable or pinned source differs. Check the revision. Do not disable verification.
- MSB8020 usually means the selected C++ toolset is missing. Install both desktop and UWP v143 tools. This builder passes the WindowsStore version as a single argument for PowerShell 5.1.
- For compiler failures, capture the first error and stage number. Redact personal paths and never post game data, keys or private builds.
- If a release already exists on the device, use the same publisher and a higher version. A fresh builder creates its own local signing identity and may install alongside a previous private build. It does not migrate saves.
- Game logs live under the package's `LocalState/logs` and saves under `LocalState/hdd`. The optional `Measure-M95.ps1` reads performance logs.

This is an unofficial UWP adaptation built with [urbz-recomp](https://github.com/abilliontokens/urbz-recomp) and [XboxXBERecomp](https://github.com/abilliontokens/XboxXBERecomp). No affiliation with EA, Maxis or Microsoft is implied. See [source and licence notes](LICENSE.md), [security](SECURITY.md) and [release checks](RELEASE.md). Share the clean source kit only. The completed APPX contains the game.
