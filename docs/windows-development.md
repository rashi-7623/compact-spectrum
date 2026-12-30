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

The UI suite includes `.\tests\experience.ps1`. It can also run separately. It compiles the Windows drawing, help and hit-test code into a temporary executable. The 38 checks use synthetic signals, a hidden client and simulated scales. Any failure returns a nonzero exit code.

The original v0.1.2-alpha baseline failed eight of thirteen checks. All original scenarios now pass. The extended matrix covers 265 and 800 logical pixels at height 104 and scales of 100%, 150% and 200%.

| Area | Regression to keep covered |
| --- | --- |
| Layout and Levels | First-row drag targets stay reachable. A steady bar keeps its height on hover in a three-row column and solo. |
| Scale | A distant impulse leaves the same Fixed waveform sample at 27 pixels. Only high tips use the remaining headroom. |
| Color | Local pink to lime stays vivid. Shared Rainbow preserves local Spectrum mapping. The themed picker edits a draft and preserves the shared palette on apply or cancel. |
| Settings | Long trace has its own Gain and Fill hints. Arrows cannot apply Stream, reset splits or toggle meter visibility. Use Space to toggle meters. With a background loaded, Right selects Remove and Enter confirms. |

Next, try the narrow layout with a physical pointer, test picker and background removal after restart in a disposable profile, and compare loud passages on Fixed Waveform and Oscilloscope. The scope still fits peaks across its own visible span. Verify desktop escape before desktop placement tests.

## Current implementation

- Hover or press Tab for one toolbar. Drag the top area to move, the graph body to swap panes and dividers to resize. Keep the compact cases above covered.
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
