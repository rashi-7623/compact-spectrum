# Compact Spectrum for Windows

## Checkpoint

The Windows-only CS31 review starts at e7bd32e and ends with the profile and video corrections in 374dd36. Work locally on feature/meter-workspace; check git status and log before resuming. The code changes for items 1–9 are locally accepted, with the independent review of item 8 explicitly incomplete. The final isolated build and machine checks for item 10 passed; interactive acceptance and installation are separate gates. No publication, push, tag, or change to a dormant port is part of this checkpoint.

Keep the usual canvas minimal, the UI and repository documentation in English, and preserve profile/preset records, meter IDs, calibration, shortcuts, and system playback and volume. Do not infer audible quality, physical control usability, or real-time smoothness from a hidden test. Keep machine paths, recordings, profiles, and detailed local evidence outside Git.

Start with [the acceptance scenarios](acceptance.md#how-to-use-this-record), break the request into observable outcomes, reproduce the failure, fix a small unit, and repeat the relevant checks before a local commit.

| Working on | Read together |
| --- | --- |
| Hover, resizing, right-click or Snap | [Canvas](acceptance.md#canvas), [Layout](acceptance.md#layout), [Placement](acceptance.md#placement), [Levels](acceptance.md#levels) |
| Settings, defaults, help or colors | [Settings](acceptance.md#settings), [Color](acceptance.md#color), [Profiles](acceptance.md#profiles) |
| Waveform, meter response or scope motion | [Waveform](acceptance.md#waveform), [Scale](acceptance.md#scale), [Levels](acceptance.md#levels), [Scopes](acceptance.md#scopes), [Color](acceptance.md#color) |
| Capture, persistence, packaging or ports | [Profiles](acceptance.md#profiles), [Delivery](acceptance.md#delivery) |

## Build and verify

See [build prerequisites](build.md). The conventional full Windows command opens a manual native settings window; use it only during an authorized interactive test with no interference with the owner's work:

    .\build.ps1 -Output Preview.exe -Test -TestUI
    blood check
    blood test
    blood lint
    git diff --check

For the final CS31 review, keep the previous Compact.exe and Preview.exe untouched and build the separate Preview-CS31-final.exe:

    .\build.ps1 -Output Preview-CS31-final.exe -Test
    .\tests\experience.ps1
    blood check
    blood test
    blood lint
    git diff --check

Use a disposable LOCALAPPDATA and temporary directory when a diagnostic writes files. The ordinary app is a single-instance program: launching another normal binary may show the existing app's settings. Do not launch it to test a separate profile while it is running.

The hidden experience suite uses actual Windows drawing and window procedures, synthetic signals and simulated display scales. It reports failures by exit code. The separate tests/profile_transactions.c is deliberately opt-in: compile with the same native libraries as tests/windows_ui.c, run from a fresh test directory with LOCALAPPDATA equal to its tx-localappdata child, and invoke write then read in separate processes. The write phase rejects an already existing profile. It injects storage failures and modal answers without showing a window.

At this checkpoint, the final separate build, portable C/Blood tests, check, test, lint, diff check, hidden experience (432/432), and separate profile transaction test (23/23 + 5/5) passed. The manual windows_ui.c test compiled but was not run because it opens a window and interactive approval had not been obtained. Thus the complete visible -TestUI invocation is **not verified**. The final build was not launched or installed during these checks. The final executable hash differs from the earlier item-9 candidate because the separate file name is embedded in version resources and the linker build identifier changes; executable .text, .data, .pdata, .tls, and .reloc are identical. The manifest and all icon resources are identical. Record the exact artifact hash before selecting the installable binary.

## Diagnostic baseline

The following records describe tests that were actually performed. The developer's hidden fixtures and independent reruns use distinct conditions; do not add them as if they were new physical user interactions.

| Item | Local change | Evidence and status |
| --- | --- | --- |
| 1. Dense canvas | 9b30d38 | Adjust padding and split hit lanes before dropping signals. At 600x104 with 6–8 panes, and at 265px narrow layouts, preserve body, caption, divider and toolbar targets across simulated 100/150/200% DPI. Independent 248/248 after correction; no physical mixed-DPI or pointer claim. |
| 2. Fixed scale | 2e7f942 | Waveform dB uses calibrated gain; quiet values relative to the chosen floor are not rejected by an unrelated linear gate. Fixed scope no longer shrinks every point for a distant peak. Linear 27px reference and previous history retained. Independent 8,925/8,925 plus dense regression. |
| 3. RMS & Peak | 090dc21 | Sensitivity first, timing-only Fast response, independent measured channels/peak marker, compact readout rules. Same synthetic PCM, bar height and 100/320% comparisons; independent 141/141 plus 251/251 regression. Some fast settings increase repeated quantized positions; actual listening preference is open. |
| 4. Stereo scope | 96f4e6a | Freeze publishes samples and their clock together; live capture keeps progressing. Previously shifting frozen samples become stable. Independent 18,174/18,174, 280 matched unpaused frames. Live visual choppiness under physical drag is not established by the frozen test. |
| 5. Long trace | e4f1e3a | Separate optional 34,560-frame Windows history; 150 and 180ms at 44.1/48/96/192kHz, above capacity disclose actual span, short FFT/trace unchanged. All-zero trace stays subdued. Independent 211/211 plus 286/286 regression. |
| 6. Settings | 6cd5fc1 | Existing context actions point to the same controls; one Advanced timing area, transient meter/state help, stable Free/snap size rows and numeric draft cancellation on wheel/scrollbar. Independent 1,070/1,070 plus 339/339 regression. Independent first-use and critical real UI re-review remains pending. |
| 7. Colors | 7da6096 | Real renderer samples in existing light/dark palette controls and native menu swatches, accurate reversed draft, fixed Ember map explanation, separate Peak Hz and Tone. Independent 609/609 plus 7 persistence checks and 377/377 native regression. Real popup/OS theme, source-video comparison and independent interactive review remain unverified. |
| 8. Windows operations | 98ffca7 | Apply scaled minimum dimensions before right/bottom anchor alignment and update fonts before resnapping. Developer's exact hidden window repro: old 7 failures -> native 426/426; 64 hidden geometry, 38 shell-boundary simulations, 8 isolated save/reload and 6 fake-packet modal checks pass. Independent QA interrupted after 71/71 preliminary checks; no final independent pass. The code was accepted on the existing developer evidence, not by completing the interrupted trial. Independent interactive review remains pending. |
| 9. Full integration | 473cc3f, 374dd36 | Stage complete profile/preset INI replacements in a unique same-directory file, serialize preset writes with the profile writer, retain original bytes on tested failures. Draw decoded video aperture, not decoder padding. Independent 111/111 including both previous partial-write failures and new-process checks; 28/28 transaction, 9/9 aperture, 432/432 developer regression. All 12 slots, synthetic legacy records, media and all eight meters examined. |
| 10. Final verification | This checkpoint | Separate build, portable C and Blood, hidden 432 checks, opt-in 28 transaction checks, manual UI compile-only and preservation of original settings/executables/shortcut evidence. Final interactive command and normal installation await approval/inspection; no claim of complete interactive acceptance. |

The application retains these existing contracts:

- At rest the window shows graphs. Hover or Tab reveals the existing compact strip. Drag the caption to move, a pane body to swap and a divider to resize. S opens Settings; Meter visibility and detail actions are separate. The footer follows the actual control and the meter's observed signal/freeze state. A frozen display or no detected signal does not describe the OS player's state.
- Placement offers Free, four edges and four corners, each measured against the selected display work area. F fits width; pinning, Windows Snap, app placement and Desktop mode are distinct. D, available tray entry, the existing Ctrl+Alt+M shortcut if registered, and the desktop controls are recovery routes. The shell-boundary simulation tested these paths without changing the user's desktop or reserving a system shortcut. It is not Win+D, real tray or OS Snap validation.
- Fixed uses stable visual gain. Waveform Linear keeps the old amplitude scale; calibrated dB at 100% adds 0dB. Live is optional, uses recent peak-dB history, and preserves raw readings. Waveform Peak Hz is the strongest component, which may be a harmonic; Tone is a separate brightness estimate. RMS & Peak has independent measurement windows, response and sensitivity.
- Long trace is separate from the 8192-frame short FFT/trace path. The optional Windows buffer retains up to 34,560 frames, reports a constrained effective duration and falls back to the short buffer if allocation fails. Freeze retains the displayed snapshot while capture continues.
- Presets > Stream arranges two wide traces with a compact RMS pair. It does not infer the DSP of the reference video. Twelve preset slots preserve saved IDs/record formats; profile and slot changes write staged copies of the whole existing file, flush and replace once, leaving the previous file intact on the tested failure paths. That is not a power-loss guarantee.
- Backgrounds use GDI+/WIC and Media Foundation; video selects only the video stream, keeps the decoder buffer stride and crops valid integer aperture metadata. Invalid media retains the previous background. Actual availability still depends on installed codecs.

## Remaining acceptance work

Do not silently convert these into passed results:

- Physical initial-use/critical re-review of settings, right-click palettes, native menu, pane movement and snap: pending approval. Test physical mixed-DPI or multiple displays only when the hardware is available. Exercise Windows Snap flyout/real drag/maximize/restore, real tray and shortcuts, Win+D, desktop recovery, taskbar/work-area changes and restart while snapped when safe. The hidden tests used the available single 100% display plus simulated DPI/geometry, not a physical two-display system.
- Real music, real Blood modal callback and loopback during physical settings and window interaction, audio-to-visual latency and high-refresh FPS. Synthetic native packet/FFT reference tests and timers are evidence of particular code paths, not perceived motion or actual audio pace. Quiet-phase timing spikes were observed in one independent synthetic run; a later run did not reproduce them. Real-world performance remains open.
- Bishu/source comparison could not be completed from an authorized original. The matching 1200px local synthetic Stream sample is not that source video. Long video and further media types/codec variants, fractional aperture support and actual file-chooser operation remain open.
- Storage under abrupt power loss or an externally modified profile, physical restart of the shipped executable and ordinary installation/shortcut use. Isolated fresh process profile tests establish consistent saved records, not these conditions. Keep the normal profile and shortcuts untouched; back up the old binary before a separately verified, authorized installation. Do not launch the executable without the appropriate interactive permission.

## Source map

| Area | Files |
| --- | --- |
| Settings, measured layout, surface and input | settings.h, settings_layout.h, settings_surface.h, controls.h, picker.h |
| Toolbar, pane geometry and placement | quick.h, layout.h, placement.h, desktop.h |
| Events and staged profile persistence | windows.c, tools.h, options.h |
| Capture, FFT and metering | capture.h, main.blood, audio_history.h, meter_core.h, dynamics.h |
| Display gain and drawing | visual.h, spectrum.h, views.h, media.h |
| Portable measurement/render regressions | tests/audio_history.c, tests/meter_core.c, Blood tests |
| Hidden UI/geometry and profile diagnostics | tests/experience.ps1, tests/experience.c, tests/profile_transactions.c |
| Interactive smoke test (requires visible desktop) | tests/windows_ui.c |
