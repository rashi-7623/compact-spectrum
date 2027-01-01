# Compact Spectrum

See the frequencies, stereo image and dynamics of whatever is playing on your desktop. Keep a thin strip above your player or arrange up to eight meters in one window.

**[Download for Windows 10 / 11 · x64 ZIP](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.3-alpha/compact-spectrum-0.1.3-alpha-windows-x64.zip)** · [0.1.3 Alpha notes](https://github.com/rashi-7623/compact-spectrum/releases/tag/v0.1.3-alpha) · [SHA-256](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.3-alpha/SHA256SUMS.txt) · [Linux 0.1.1](https://github.com/rashi-7623/compact-spectrum/releases/tag/v0.1.1-alpha)

![Spectrum, stereo scope, spectrogram, waveform and stereo levels on Windows](docs/windows.png)

## Start on Windows

1. Extract the ZIP and open **Compact.exe**. The portable alpha is unsigned. No installer is required.
2. Play audio through the default Windows output. Compact Spectrum analyzes the signal in memory without recording audio, uploading it or changing playback.
3. Press **S** and open **Meters**. Toggle a meter to show it, or select its name to tune it.

**Try a compact layout.** Save your current setup in one of 12 preset slots, then choose **Presets → Stream**. The left waveform shows the envelope, the center bars show stereo levels and the right trace shows individual sample peaks over a shorter time span.

## What's new in 0.1.3

- Small windows keep more room for the graphs. Hovering over the controls keeps the level bars at the same scale.
- Fixed gain holds the oscilloscope steady through loud peaks. The waveform now respects its dB floor at 100% gain.
- Long trace can show 180 ms at 192 kHz. Freeze holds the stereo scope still while audio continues.
- Palette previews reflect the meter colors. Level sensitivity and timing have separate controls.
- Settings and presets are saved together. Video backgrounds crop padding from supported decoders.

## Controls

Hover or press **Tab** to reveal the toolbar. Right-click a meter for its main adjustment, palette and pane size controls.

| To do this | Use |
| --- | --- |
| Move the window / swap meters / resize panes | Drag the top area / graph body / divider |
| Freeze or resume | **Space** |
| Fit the monitor width / cycle layouts | **F** / **L** |
| Place the window | Monitor icon → edge, corner or **Free** in the center |
| Enter or leave desktop mode | **D** with the window focused. To return, use the tray menu or **Ctrl + Alt + M** if available. |
| Select a view | **1** Spectrum · **2** Waveform · **3** Spectrogram · **4** Stereo scope |
| Toggle stereo levels | **5** RMS & Peak |
| Select a scope or meter | **6** Oscilloscope · **7** VU · **8** Long trace |

### Tune the display

**More movement.** Increase **Sensitivity** in RMS & Peak. At 100% the scale is linear in dB. For quicker timing, right-click the bars and select **Fast response (timing only)**. Open **Advanced** for the measurement windows, rise and decay. A taller pane makes small changes easier to see.

**Color by sound.** Right-click Waveform and choose **Palette → White bass / violet highs**. In **Color by**, **Peak Hz** follows the strongest frequency, which can be a harmonic. **Tone** follows brightness, so cymbals can change the color even over steady bass. Choose **Shared** to follow the global palette.

**Compare levels.** Choose **Fixed** for a stable reference. **Live** adapts the display to recent audio. Neither affects speaker volume.

## Troubleshooting

- **Chrome says "virus detected" / Defender blocks it?** The alpha is unsigned and rarely downloaded, so Chrome and Windows Defender may flag it on reputation alone. In Chrome open **chrome://downloads**, choose **Keep**, then **Keep anyway**. If Defender quarantines it, open **Windows Security > Virus & threat protection > Protection history**, select the Compact Spectrum entry, and choose **Allow**. Verify the ZIP against the SHA-256 linked above before running it.
 If Chrome shows no **Keep** option, download it with PowerShell instead: press **Win+R**, type `powershell`, press Enter, then paste this and press Enter:

  ```powershell
  Invoke-WebRequest "https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.3-alpha/compact-spectrum-0.1.3-alpha-windows-x64.zip" -OutFile "$env:USERPROFILE\Downloads\compact-spectrum-0.1.3-alpha-windows-x64.zip"
  ```

  The ZIP lands in your Downloads folder.
- **Flat graphs?** Check that the player uses the default output and press **Space** if the display is frozen.
- **Settings open instead of a second window?** Compact Spectrum runs one instance. Look for the existing window or tray icon.
- **Updating?** Quit the running copy before replacing the extracted files. Settings and presets live in `%LOCALAPPDATA%\CompactSpectrum`. Back up that folder before trying an alpha.

<details>
<summary>Linux 0.1.1 · Downloads, controls and troubleshooting</summary>

[Ubuntu 22.04 / 24.04 (.deb)](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.1-alpha/compact-spectrum-0.1.1-alpha-linux-amd64.deb) · [Portable tar.gz](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.1-alpha/compact-spectrum-0.1.1-alpha-linux-amd64.tar.gz) · [SHA-256](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.1-alpha/SHA256SUMS.txt)

Linux x86-64 shows one main view and optional stereo levels. Press **S** for the meter menu, **C** for palettes, **T** for the theme, **G** for the grid, **H** for spectrum peaks and **L** for live scaling. Preferences are saved on exit.

Extract the portable archive and run `./compact-spectrum` inside its folder. On Ubuntu, you can also open a terminal in the download folder and run

```sh
sudo apt install ./compact-spectrum-0.1.1-alpha-linux-amd64.deb
compact-spectrum
```

The portable build needs glibc 2.35 or later, GTK 3 with SVG support, libpulse and libpulse-mainloop-glib. Audio capture uses PulseAudio or PipeWire with `pipewire-pulse`. An ALSA-only session is unsupported.

If the graph stays flat, check that the player is using the system default output. Run `pactl info` to check the sound server and default sink. Use the app inside your normal desktop session.

![Linux spectrum view with a test signal and right-edge L/R meters](docs/linux.png)

</details>

## Development

[Build and test](docs/build.md) · [Windows verification](docs/windows-development.md) · [Report a problem](https://github.com/rashi-7623/compact-spectrum/issues/new) · [MIT license](LICENSE)

For a reproducible report, include the app version, operating system, output sample rate, display scale, layout and the steps that triggered the issue.
