# Compact Spectrum

A real-time visualizer for the sound playing on your desktop. Inspect frequencies, stereo width and levels without changing what you hear.

**[0.1.2 · Early alpha](https://github.com/rashi-7623/compact-spectrum/releases/tag/v0.1.2-alpha)** · Windows · Linux 0.1.1 · [MIT](LICENSE)

![Compact Spectrum on Windows showing the spectrum, stereo field, spectrogram, waveform and a stereo level meter](docs/windows.png)

## Download

| Platform | Download for x86-64 | Start |
| --- | --- | --- |
| Windows 10 / 11 | [Portable ZIP](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.2-alpha/compact-spectrum-0.1.2-alpha-windows-x64.zip) | Extract all files and open `Compact.exe`. |
| Ubuntu 22.04 / 24.04 | [Debian package](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.1-alpha/compact-spectrum-0.1.1-alpha-linux-amd64.deb) | Open the package in your software installer, then launch **Compact Spectrum**. |
| Other Linux desktops | [Portable archive](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.1-alpha/compact-spectrum-0.1.1-alpha-linux-amd64.tar.gz) | Extract it and run `./compact-spectrum` inside the extracted folder. |

Play audio through your default output, then press **S** to open settings. Press **Space** to freeze or resume the display.

These builds are unsigned. Verify your download with the SHA-256 checksums for [Windows 0.1.2](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.2-alpha/SHA256SUMS.txt) or [Linux 0.1.1](https://github.com/rashi-7623/compact-spectrum/releases/download/v0.1.1-alpha/SHA256SUMS.txt). There is no macOS build yet.

<details>
<summary>Linux setup and troubleshooting</summary>

On Ubuntu, you can also open a terminal in the download folder and run

```sh
sudo apt install ./compact-spectrum-0.1.1-alpha-linux-amd64.deb
compact-spectrum
```

The portable build needs glibc 2.35 or later, GTK 3 with SVG support, libpulse and libpulse-mainloop-glib. Audio capture uses PulseAudio or PipeWire with `pipewire-pulse`. An ALSA-only session is unsupported.

If the graph stays flat, check that the player is using the system default output. Run `pactl info` to check the sound server and default sink. Use the app inside your normal desktop session.

![Linux spectrum view with a test signal and right-edge L/R meters](docs/linux.png)

</details>

## Controls

| Key | View | Key | View |
| --- | --- | --- | --- |
| 1 | Spectrum · 20 Hz to 20 kHz | 4 | Stereo scope |
| 2 | Waveform | 6 | Oscilloscope |
| 3 | Spectrogram | 7 | VU meter |

**5** toggles the RMS and peak meter. **Tab** toggles the toolbar. **S** opens settings on Windows or the meter menu on Linux.

**Windows 0.1.2** · Hover over the graph for settings, pin, desktop placement, fit to width, layout and freeze. Drag the top edge to move the window, a graph to swap positions or a divider to resize. **F** fits the monitor width. **L** cycles grid, row and column. Up to eight meters can share the window. Right-click a meter to choose a palette, reverse it or edit three colors. Choose Shared to follow Appearance. Drag the top area to the screen edge for Windows Snap. The monitor icon opens a separate grid of eight placements with Free in the center.

In **Meters**, use a switch to show a meter or select its name for advanced controls. **Layout** controls the grid and pane arrangement. **Placement** lets you pick a monitor, dock to an edge, move to a corner or return to **Free**. Dragging from the top releases a snapped window.

**Scale** applies to all meters. Fixed gain at 100% matches 1000% in earlier builds. Live follows the average of recent stereo peaks. Increase **Averaging** to ignore short jumps or **Response** for a more gradual adjustment. Live changes the displayed range, so use Fixed for calibrated comparisons.

**Presets → Stream** places a rainbow waveform, slim stereo bars and a long sample trace side by side. Save your current layout in one of 12 slots first if you want to switch back. **8** selects Long trace. Its time span is limited by the most recent 8192 stereo frames. Tone colors each 5 ms block by its brightness. Right-click the waveform and choose **White bass / violet highs** for the Frost palette.

**Waveform → Color by → Peak Hz** uses the strongest frequency at each point in time. This can be a harmonic. **RMS & Peak** has separate averaging and peak windows, rise and decay controls, and **Dynamic color** for level-dependent bars. Sensitivity at 100% keeps a linear dB scale. Higher settings accentuate changes around recent music levels. For a fast starting point, right-click the bars and choose Fast response.

**D** switches to desktop mode. Hover over an exposed part of the desktop for window, settings and close controls. **Ctrl + Alt + M** or the tray menu returns to window mode.

**Linux** shows one main view plus the optional stereo meter. Use **C** to cycle palettes, **T** for the theme, **G** for the grid, **H** for spectrum peaks and **L** for live scaling. Preferences are saved on exit.

## Development

The app monitors the default output in memory. It does not save audio, send it over the network or change playback. This alpha is intended for visual monitoring. Controls and preset formats may change.

[Build from source](docs/build.md) · [Report a problem](https://github.com/rashi-7623/compact-spectrum/issues/new) · [License](LICENSE)
