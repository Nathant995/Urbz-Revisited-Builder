# Local build and reporting

Review the scripts and work in a trusted local directory. Run the builder without elevation. Only the optional Windows certificate trust step in the README requires an administrator.

- The scanner lists top-level .iso and .xiso files in GameDisc. It skips reparse points and checks partition signatures, directory links, extent bounds and executable hashes. The build rechecks the selection with the image open for reading. The scanner is a compatibility check, not a sandbox for hostile media.
- The GUI passes the selected filename in the child environment. No filename is evaluated as a shell command. The launcher's execution policy setting applies only to its PowerShell process.
- On an online build the packer requests up to seven fixed HTTPS source paths on raw.githubusercontent.com. It rejects redirects and verifies SHA-256 after normalising line endings. Disc contents, filenames and hashes are not part of the requests. The GUI scan performs no downloads. Use Offline for cached inputs or -Upstream for a local checkout.
- The packer is compiled from the supplied Go source with automatic Go toolchain and module downloads disabled. Windows SDK tools and OS certificate checks can have their own network behaviour.
- A new signer uses a unique subject and a non-exportable private key in the current user's personal store. Only its public certificate is exported. The builder does not change trust settings, deploy the app or request Xbox credentials. The UWP manifest declares no additional capabilities.
- Keep GameDisc, .local and Output private. The working directory contains an extracted executable, generated code, downloaded inputs and intermediate binaries. Output contains the disc inside the APPX. Deleting .local after a build removes the source cache and forces a fresh build. It does not remove certificates or installed saves.
- For a security issue, contact the maintainer privately with the stage, version, reproduction steps and a redacted error. Never attach media, executable files, signing keys, console credentials, save data or full build folders.
