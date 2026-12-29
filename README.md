# Compact Spectrum

**Alpha · Windows 10 and 11 · Source only**

Compact Spectrum visualizes audio playing through the default Windows output device. It listens through WASAPI loopback and leaves playback unchanged.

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
