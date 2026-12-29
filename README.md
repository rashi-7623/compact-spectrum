# Compact Spectrum

**Alpha 0.1.0 · Windows 10 and 11 · Download and run, no install**

![Built with Codex](https://img.shields.io/badge/Built_with-Codex-000000?style=flat-square)

Compact Spectrum visualizes audio playing through the default Windows output device. It listens through WASAPI loopback and leaves playback unchanged.

## Download and run (clients)

**[Download Compact Spectrum 0.1.0-alpha (zip)](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.0-alpha/Compact-Spectrum-0.1.0-alpha.zip)**

1. Download the zip above and extract it anywhere.
2. Run `Compact.exe`. There is no installer and nothing else to set up.
3. Play audio through your default Windows output device; the display follows it automatically, including when you switch output devices.

The alpha build is not code-signed yet, so Windows SmartScreen may show
"Windows protected your PC" on first run. Choose **More info → Run anyway**
if you received the zip from the project owner. Settings and presets are
stored locally in `%LOCALAPPDATA%\CompactSpectrum`.

Compact Spectrum only *reads* the audio mix of your default output device
(WASAPI loopback) to draw the display. It does not record audio, does not
send anything over the network, and does not change playback.

Found a bug or have a request? Please open an issue:
https://github.com/rashi-7623/compact-spectrum/issues
Include your Windows version, output device, and what you expected to see.

## Views

- **Spectrum** shows levels across 20 Hz to 20 kHz by default.
- **Waveform** and **spectrogram** show recent audio over time.
- **Stereo scope** shows stereo width and channel relationships. **Oscilloscope** shows individual signal cycles.
- **RMS & Peak** and **VU** show levels and dynamics.

Combine up to four views, add a slim stereo meter, or pin the visualization to the desktop. Choose a fixed scale or let Live follow the signal. Colors, backgrounds and layouts can be saved as local presets.

## Build and run

Install Blood with its LLVM toolchain under `%LOCALAPPDATA%\Programs\Blood`. From the project directory in PowerShell, run

```powershell
.\build.ps1 -Test
.\Compact.exe
```

The build runs the C and Blood tests before linking the Windows application. Close any running instance before rebuilding.

## Controls

| Action | Shortcut |
| --- | --- |
| Show or hide quick controls | Click the graph or press Tab |
| Open settings | Right-click or press S |
| Freeze or resume the display | Space |
| Toggle the stereo level meter | 5 |
| Return from desktop mode | Ctrl + Alt + M or use the tray icon |

Hover over a setting for help. Open the arrow beside a meter for its advanced controls.

## Development status

This is an early development build. Features, settings and preset formats may change before a stable release. The app currently provides visual monitoring only. It does not process, route or adjust audio output.

The FFT is written in Blood. The meter engine uses C11, with a Windows host for audio capture, rendering and window management.

## License

MIT. See [LICENSE](LICENSE).

## Temporary packaging note

This client download package (zip, license, version info, and this README
section) was prepared temporarily by Muse on 2026-12-30 so the first alpha
clients can download and run the app. It is a stopgap, not the project's
release process. Development and release management are handed back to
Codex; Codex should review, replace, or formalize this packaging (signing,
GitHub Releases, versioning) as part of taking the project over.
Known gap left for Codex: `Compact.exe` has no Windows version-info
resource yet. Adding VERSIONINFO to `compact.rc` fails to link because
Blood embeds its own VERSIONINFO resource (duplicate resource error,
verified 2026-12-30), so version metadata needs to go through Blood's
packaging configuration instead.
