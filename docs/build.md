# Building Compact Spectrum

The C11 rendering and audio history code is shared. Windows uses Blood for the FFT and a native Windows host. Linux uses GTK 3, Cairo, the PulseAudio client API and a C11 FFT with the same calibration tests.

## Windows x64

See the [Windows development checkpoint](windows-development.md) for current UI work and acceptance tests.

Use PowerShell with Blood and its LLVM tools installed in `%LOCALAPPDATA%\Programs\Blood`. The alpha was built with Blood 0.0.25.

The Windows x64 build recreates its native library. If GNU-target Clang emits a stack-probe reference, the build links only the matching compiler-rt `chkstk.S.obj` from that Clang installation, preserving Windows guard-page checks. It validates the symbol, target and object architecture; a missing or mismatched runtime fails the build. The embedded runtime is Apache-2.0 with LLVM Exceptions. The Windows archive README carries the attribution.

```powershell
.\build.ps1 -Test -TestUI
.\Compact.exe
```

The UI smoke test briefly opens an isolated settings window, then runs the hidden rendering checks. For a non-interactive build, omit `-TestUI` and run `.\tests\experience.ps1` separately.

Close the app before rebuilding it in place. For an unsigned local test only, run `.\package-windows.ps1 -TestOnly`. Test archives stay in `native/test-packages`.

For a reviewed Windows release, run `.\package-windows.ps1 -Thumbprint <publisher-certificate-thumbprint> -TimestampServer <provider-URL>` with a trusted code-signing certificate in CurrentUser/My. Use only the printed output directory under `native/dist` for the ZIP and its matching SHA256SUMS.txt. Older packages can remain in the parent directory.

If Defender quarantines a build, pause distribution. Run `.\tests\windows-detection.ps1` on the affected device to read detection history without restoring files. Investigate the exact artifact and request [Microsoft review](https://www.microsoft.com/en-us/wdsi/filesubmission) before resuming distribution. A valid signature identifies the publisher and does not establish safety.

Settings and presets live under `%LOCALAPPDATA%\CompactSpectrum`. To uninstall, turn off **Start at sign-in** if enabled, quit and remove the extracted folder.

## Linux

On Ubuntu 22.04 or 24.04 with a working desktop audio server:

```sh
sudo apt install build-essential pkg-config libgtk-3-dev libpulse-dev librsvg2-common
sh linux/build.sh
./native/compact-spectrum
```

The build runs the portable meter, audio history and FFT tests. To create a Debian package and portable tarball, run `sh linux/package.sh` after building. Both files are written to `native/dist`. The desktop entry and icon are part of the Debian package.

Preferences are stored in `$XDG_CONFIG_HOME/compact-spectrum/settings.ini`, normally `~/.config/compact-spectrum/settings.ini`. Remove the installed package with `sudo apt remove compact-spectrum` or delete the portable folder.

[Linux CI](../.github/workflows/linux.yml) tests the installed package on Ubuntu 22.04 and the same binary extracted from the tarball on Ubuntu 24.04. It sends test tones to virtual outputs, checks the rendered windows under Xvfb, switches the default sink and checks saved preferences. Run the integration script only on disposable runners because it changes the audio session.
