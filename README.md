# Compact Spectrum

See the frequencies, stereo image and dynamics of whatever is playing on your desktop. Keep a thin strip above your player or arrange up to eight meters in one window.

**[Download for Windows 10 / 11 · x64 ZIP](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.4-alpha/compact-spectrum-0.1.4-alpha-windows-x64.zip)** · [0.1.4 Alpha notes](https://github.com/rashi-7623/compact-spectrum/releases/tag/v0.1.4-alpha) · [SHA-256](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.4-alpha/SHA256SUMS.txt) · [Linux 0.1.1](https://github.com/rashi-7623/compact-spectrum/releases/tag/v0.1.1-alpha)

![Spectrum, stereo scope, spectrogram, waveform and stereo levels on Windows](docs/windows.png)

## Start on Windows

1. Extract the ZIP and open **Compact.exe**. The portable alpha is unsigned. No installer is required.
2. Play audio through the default Windows output. Compact Spectrum analyzes the signal in memory without recording audio, uploading it or changing playback.
3. Press **S** and open **Meters**. Toggle a meter to show it, or select its name to tune it.

**Try a compact layout.** Save your current setup in one of 12 preset slots, then choose **Presets → Stream**. The left waveform shows the envelope, the center bars show stereo levels and the right trace shows individual sample peaks over a shorter time span.

## What's new in 0.1.4

**Build your own layout.** Left-click a graph to show or hide meters. Drag a graph toward another pane's edge to split it, between panes to insert it, or over the center to swap. The preview shows where it will land. Drag a divider to resize. Save the result in a preset slot.

**See the bass.** Right-click Waveform and select **Palette → Rainbow**. Bass hits now produce longer stretches of red and deep red, while brighter sounds move toward green and blue. Frost keeps its original direction. Existing explicit palette settings are preserved.

**Make a gradient.** Right-click a meter and choose **Edit gradient**. Adjust 2–16 color stops, move them along the ramp or use **Reverse** inside the editor. The menu previews the actual colors.

**Keep lines visible.** In **Appearance**, adjust background darkness and media opacity independently. Darkness starts at 50%. New oscilloscope and stereo scope setups use adaptive Mono. The unfilled part of RMS & Peak lets the background show through.

**Keep watching while you adjust.** Capture and drawing continue during native menus and window moves. This can use more CPU during interaction. Video backgrounds can still cause uneven frame pacing on some systems.

[Release notes and upgrade details](CHANGELOG.md)

## Controls

Hover or press **Tab** to reveal the toolbar. Right-click a meter for its main adjustment, palette and pane size controls.

| To do this | Use |
| --- | --- |
| Move the window / dock or swap meters / resize panes | Drag the top area / graph body / divider |
| Freeze or resume | **Space** |
| Fit the monitor width / cycle layouts | **F** / **L** |
| Place the window | Monitor icon → edge, corner or **Free** in the center |
| Enter or leave desktop mode | **D** with the window focused. To return, use the tray menu or **Ctrl + Alt + M** if available. |
| Select a view | **1** Spectrum · **2** Waveform · **3** Spectrogram · **4** Stereo scope |
| Toggle stereo levels | **5** RMS & Peak |
| Select a scope or meter | **6** Oscilloscope · **7** VU · **8** Long trace |

### Tune the display

**More movement.** Increase **Sensitivity** in RMS & Peak. At 100% the scale is linear in dB. For quicker timing, right-click the bars and select **Fast response (timing only)**. Open **Advanced** for the measurement windows, rise and decay. A taller pane makes small changes easier to see.

**Color by sound.** In **Color by**, **Peak Hz** follows the strongest frequency, which can be a harmonic. **Tone** follows brightness, so cymbals can change the color even over steady bass. Choose **Shared** to follow the global palette.

**Compare levels.** Choose **Fixed** for a stable reference. **Live** adapts the display to recent audio. Neither affects speaker volume.

**Desktop mode.** The classic overlay remains available. Use **Protect icons** to leave space around shortcuts. This mode can leave visible gaps around icons.

## Troubleshooting

- **Download blocked or quarantined?** Stop and leave the file quarantined. Report the release version and detection name without personal paths. A matching checksum alone does not prove safety.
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
