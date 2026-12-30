# Compact Spectrum for Windows

## Checkpoint

Work locally on `feature/meter-workspace`. Check `git status -sb` and `git log -5 --oneline` before resuming. Windows v0.1.2-alpha includes the workspace controls. Preserve profiles, IDs, calibration and shortcuts. Keep recordings and machine-specific details outside Git.

**Project rule for voice and text requests.** Take the full description in one pass. The developer handling the request owns the breakdown. Follow [the task workflow](acceptance.md#how-to-use-this-record) and the relevant checks below. Implement and verify one outcome at a time, then review the combined result. Run the diagnostics before and after changing behavior.

| Working on | Read together |
| --- | --- |
| Hover, resizing, right-click or Snap | [Canvas](acceptance.md#canvas), [Layout](acceptance.md#layout), [Placement](acceptance.md#placement), [Levels](acceptance.md#levels) |
| Settings, defaults, help or colors | [Settings](acceptance.md#settings), [Color](acceptance.md#color), [Profiles](acceptance.md#profiles) |
| Waveform, meter response or scope motion | [Waveform](acceptance.md#waveform), [Scale](acceptance.md#scale), [Levels](acceptance.md#levels), [Scopes](acceptance.md#scopes), [Color](acceptance.md#color) |
| Capture, persistence, packaging or ports | [Profiles](acceptance.md#profiles), [Delivery](acceptance.md#delivery) |

## Build and verify

See [build prerequisites](build.md). From the repository root in PowerShell, use a separate output while Compact is running.

```powershell
.\build.ps1 -Output Preview.exe -Test -TestUI
blood check
blood test
blood lint
git diff --check
```

`-Test` runs the C and Blood tests. `-TestUI` briefly opens an isolated native test window on an interactive desktop. It sends input to the real window procedures without loading the user's profile. Launching another normal instance opens settings on the running copy. Quit it normally before testing a different executable.

## Diagnostic baseline

Run `.\tests\experience.ps1` separately. It compiles the real Windows drawing, help and hit-test code into a temporary executable. It uses synthetic input and a hidden window. It returns 1 for any failed check. Keep the failures visible and compare individual results. Promote resolved cases into the regular suite. Passing the regular suite alone leaves these cases open.

On the v0.1.2-alpha source, 5 of 13 checks passed. These include Frost endpoints, frequency versus level/time, vivid shared interpolation, the column fixture and the linear dB midpoint. Eight checks failed. These are regression targets, including a proposed independence check for shared color changes.

| Area | Reproduction | Observed | Where to start |
| --- | --- | --- | --- |
| Layout and Levels | 800 x 104, three rows, levels first | No draggable center rows in the first pane. Hover takes the constant bar from 23 to 0 pixels. Solo goes from 78 to 57. | `windows.c` caption hit testing and levels inset, `layout.h` |
| Scale | Fixed at default gain, change only a distant block from 0.1 to 1 | Same column shrinks from 27 to 5 pixels. | `views.h` peak fit in Waveform, check Oscilloscope too |
| Color | Local custom pink to lime, then shared Rainbow | Local midpoint saturation 0.238 and value 0.659. Shared choice resets Spectrum Level to Frequency even with local colors. | `meter_core.h` sampleStop and mapPalette, `settings.h` local picker still uses ChooseColorW |
| Settings | Hover Long trace Gain and Fill | Gain describes Spectrogram. Fill gives generic help. | `settings.h` panelHint and `controls.h` |

For the next relevant change, first reproduce the disappearing top pane with real pointer input. Confirm the desktop escape path before testing desktop placement. Check the other risks below alongside each change. No interactive fix is implied by this baseline.

## Current implementation

- Hover or press Tab for one toolbar. Drag the top area to move, the graph body to swap panes and dividers to resize. Check the compact exceptions above.
- Press S for Settings. Meters separates visibility switches from detail pages. Layout owns the shared grid. Scale applies to all eight meters. Appearance, Placement and Presets have separate pages. Navigation and hover or focus help remain visible while overflowing content scrolls. Use the wheel, scrollbar, Page Up/Down or Home/End.
- Placement lets you choose a display and one of four edges or four corners within its work area. Top and bottom span the width. Left and right span the height. Free restores free placement. Dragging the top area also releases a snap. F fits width. Desktop mode remains separate. D, the tray menu and Ctrl+Alt+M provide ways back.
- New profiles use Ember, Fixed and Linear waveform amplitude. Trace gain at 100% matches the previous 1000%. For dB displays 100% adds 0 dB.
- Live averages the stronger channel peak in each 5 ms block in dB over 800 ms by default. It ignores silence and applies three stages of smoothing within the selected limits. Averaging ranges from 100 to 3000 ms. Response defaults to 1200 ms. A soft knee keeps transient peaks visible on the Live waveform. Playback and raw measurements are unchanged.
- Waveform defaults to Peak Hz. It uses the strongest audible stereo FFT peak for each slice, which may be a harmonic. Level and Time remain available. RMS & Peak has independent measurement windows, rise and decay controls and optional whole-bar Dynamic color per channel.

## Earlier verification and next checks

The native tests cover audio history, meter rendering, a brief full-scale transient, peak frequency and color history, gain calibration, rise and decay. The UI smoke test exercised all eight positions on two displays, Free, top and center drag targets, Live, sidebar navigation, wheel input over a numeric editor, keyboard scrolling, the picker and a short simulated 150% viewport. The running Windows build was also checked with desktop audio and existing presets.

The main window delegates caption dragging to Windows. During system moves, sizing and menus, a timer drains loopback capture and invokes the same Blood FFT with separate buffers. The native Windows build was exercised with top-edge Snap Layouts, maximize, restore, the hover flyout, the right-click menu, desktop recovery, slot 12 save/load and a narrow stereo pair moved to the left. UI tests cover pane ordering and divider drags at 100%, 150% and 200% logical scale. The standalone C UI test omits the Blood modal callback.

Presets > Stream places Waveform (Tone), RMS & Peak and Long trace in a row. The latter uses signed sample extrema over up to 8192 frames. Workspace and PresetWorkspace records carry per-meter color stops, extra dividers, response sensitivity and trace settings. Stored mode IDs 0–6 are unchanged. Legacy 300 ms / -72 dB layouts start at 35 ms and the previous default peak window in the active profile moves to 10 ms. Compare Sensitivity 100% with 320% using quiet and limited music before further tuning.

Next, verify physical mixed-DPI transitions, unplug and reconnect, taskbar work-area changes and restarting while snapped. Recheck desktop recovery, pinning and transparent strips after each placement change. Exercise a precision touchpad and keyboard focus on short displays. Compare Live on sustained quiet passages and abrupt music transitions against Fixed before changing the defaults again.

## Source map

| Area | Files |
| --- | --- |
| Settings, measured layout, surface and input | `settings.h`, `settings_layout.h`, `settings_surface.h`, `controls.h`, `picker.h` |
| Toolbar, pane geometry and placement | `quick.h`, `layout.h`, `placement.h`, `desktop.h` |
| Events and persistence | `windows.c`, `tools.h`, `options.h` |
| Capture, FFT and metering | `capture.h`, `main.blood`, `audio_history.h`, `meter_core.h`, `dynamics.h` |
| Display gain and drawing | `visual.h`, `spectrum.h`, `views.h` |
| Regression tests | `tests/audio_history.c`, `tests/meter_core.c`, `tests/windows_ui.c`, Blood tests |
| Experience diagnostics | `tests/experience.ps1`, `tests/experience.c`, [acceptance scenarios](acceptance.md) |
