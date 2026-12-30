# Compact Spectrum for Windows

## Checkpoint

Start from the current tip of `feature/meter-workspace`. Commit `60dd124` is the last application change before project setup. The tasks below are planned work. The current public alpha predates this layout. Keep development local and focus on Windows until the interface is approved.

Run `.\build.ps1 -Test`, `blood check` and `blood lint` from the repository root. See [build instructions](build.md) for prerequisites. Use `-Output Preview.exe` while the main executable is running. Only one instance can run, so launching a second copy opens the existing instance's settings.

## Next implementation sequence

### 1. Reproduce the settings scroll problem before replacing the UI

- Start with Meters, then open Spectrum advanced settings. Try the wheel over the name, a switch, a slider and empty space, with and without focus. Repeat after entering a numeric value and in a short work area at 125% and 150% scaling.
- The current panel scales a 486 × 505 design to the work area. Scroll calculations use hard-coded content bounds and wheel dispatch lives on the panel. Some lists scroll under specific conditions. The owner could not reliably discover or use scrolling. Record which inputs fail before attributing a cause.
- Capture the baseline for keyboard focus, hover explanations, control values and saved profiles. Use a separate test profile. Leave real presets intact.

### 2. Rebuild the settings structure

Separate settings data, navigation, layout, input and drawing. Keep the existing native renderer and audio path. Start with a vertical slice from Meters to Spectrum.

- Give each setting a stable identity, label, unit, bounds, help and visibility rule. Bind to existing values. Avoid tab-specific row numbers and duplicate state. Keep one source of truth for shared grid visibility.
- Generate a single measured list of row rectangles. Use it for drawing, clipping, hit testing, numeric editors, keyboard focus, hover and accessibility. Compute scrolling from content and viewport height. Preserve scroll and focus when returning from a detail view.
- Keep navigation and the help footer visible. Support wheel, precision trackpad deltas, draggable scrollbar, Page Up/Down, Home/End and keyboard focus scrolling. Route input over child controls. Only scroll overflowing content. Do not shrink text to fit or change a slider under the pointer by accident.
- Proposed navigation: Meters, Appearance, Placement, Presets. Put switches on every meter. Open advanced options from its name or chevron. Surface shared layout and grid in Meters and link the same grid setting from Spectrum. Keep optional Live limits and dB floor contextual. Separate window placement from desktop-only preferences.
- Keep beginner explanations on hover and keyboard focus. Use a neutral background, restrained color, rounded switches, optically centered text, clear icons, visible keyboard focus and short transitions. Avoid status chatter, permanent highlight stripes and redundant entry points. Keep Edit at the end of the palette choices.

### 3. Simplify the main window

- Remove More controls, its chevron and collapse state. Show one compact top-left toolbar on hover, with settings, pin, placement, fit, layout and freeze. Keep minimize and close unframed at the right. Hide controls when the pointer leaves. Keep keyboard access and axis labels independent of drawer state. Opening controls must never shift grid lines or change window bounds.
- Increase the top drag area from 37 UI units. Start around 52 with a height limit for short strips. Give resize borders, controls and dividers priority. Preserve graph swapping and divider resizing below the drag area. A central drag must never move the window.
- Keep rendering while dragging either window. Check tiny and wide windows and the transparent background.

### 4. Add monitor and snap presets

Keep one-click width fit and its F shortcut. Add a placement picker for the current screen or another connected display. Show a small visual diagram with accessible names. Support top, bottom, left, right, four corners and free placement.

- Use the selected monitor's usable work area. Top/bottom span its width and retain strip height. Left/right span its height with a sensible adjustable strip width. Corners retain the window size within bounds. Preserve free bounds for restoration. Keep this distinct from desktop wallpaper mode.
- Resolve the monitor by stable device identity, including negative coordinates. Preserve placement across restart. Recompute after DPI, taskbar, display or work-area changes. Fall back visibly when the display is removed. Define dragging away as returning to free placement.
- Test both monitors, all anchors, changing taskbar edges, mixed DPI, reconnect, restart, pin and desktop transitions. Preserve icon and taskbar visibility, desktop hover controls, tray access and Ctrl+Alt+M recovery.

## Existing behavior to preserve

Ember, Fixed, Linear waveform, four panes and a narrow palette-aware RMS/peak meter. Waveform, stereo and oscilloscope gain at 100% uses the old 1000% calibration. Keep smooth bounded Live scaling, stereo separation, stationary grid lines, six simultaneous graphs, saved layouts and presets, media backgrounds and light/dark themes.

## Source map

| Area | Files |
| --- | --- |
| Windows events, sizing, settings persistence | `windows.c`, `desktop.h`, `tools.h` |
| Toolbar, panel, controls and motion | `quick.h`, `settings.h`, `controls.h`, `chrome.h`, `motion.h`, `picker.h` |
| Pane geometry and persisted options | `layout.h`, `options.h`, `visual.h` |
| Capture, FFT and plots | `capture.h`, `main.blood`, `meter_core.h`, `spectrum.h`, `views.h` |
| Regression tests | `tests/audio_history.c`, `tests/meter_core.c`, Blood tests |

After each step, run the build and tests, exercise the real window and update this checkpoint with observed results. UI screenshots alone cannot verify wheel routing, dragging or placement recovery.
