# Compact Spectrum for Windows

## Local delivery rule

For Windows development, deliver verified changes through the existing Compact.exe and the user's usual shortcut by default. Use isolated profiles and separate builds during development. Keep a working feature in place when its proposed replacement is unverified. Never silently disable it in the normal app. A preview-only handoff is appropriate when explicitly requested or when a concrete blocker prevents integration. Explain that blocker.

## Current checkpoint: normal Windows app

The normal app retains the legacy click-through Desktop overlay, icon protection, opacity, tray controls and Ctrl+Alt+M recovery. The experimental behind-icons renderer stays confined to tests. The normal app includes modal refresh, Waveform and gradient edits, docking, meter menus and media contrast. Use the existing normal profile. Preview settings are separate and never silently imported.

Next: verify legacy Desktop entry and recovery on a real desktop, then measure stationary holds with audio and laptop video frame pacing. The archived preview measurements below are historical, not performance claims for the normal executable.

## Windows 0.1.4 Alpha verification

The packaged x64 executable and a separate build after the visible UI smoke test matched byte for byte. Native tests, Blood check/test/lint, UI smoke at three scales and 454 experience checks passed. The earlier local integration also passed isolated profile round trips. Test the actual ZIP on a second device before drawing conclusions about detection or laptop performance.

For Windows alpha packaging follow [the build guide](build.md#windows-x64). Unsigned alpha archives must be labeled. Signing requires a verified certificate and timestamp. Never publish a quarantined archive.

## Historical CS01Flow preview

The 0.1.3 Alpha distribution issue remains open: quarantine was reported on a second device. A local preview is not a signed release or an assurance about anti-malware detection. See [Windows packaging](build.md#windows-x64).

The local branch adds native modal rendering, more responsive Waveform colors, a stop-based gradient editor, flexible dock layouts, native themed meter menus, and media-aware contrast. The named local deliverable is Preview-CS01Flow-safe.exe, a Window-only preview. The real Desktop attachment adapter is compiled out. The previous separately archived Desktop experiment passed owned mock tests but real Explorer attachment, input, taskbar behavior and manual return are not verified. The existing ordinary Compact.exe is intentionally unchanged; there is no release or installation claim. Preserve meter IDs, calibration, old profile records, twelve preset slots, shortcuts and dormant ports. Keep the usual canvas graph-only; user interface and repository documentation are in English. Keep private profiles, recordings, machine paths and full measurement evidence outside Git.

Start with [the acceptance scenarios](acceptance.md#how-to-use-this-record). Establish an observable failure, make a small change and rerun an independent check.

## Current behavior and evidence

The short commit IDs identify independently reviewed local stages, not a new release.

| Stage | Local change | Result and limit |
| --- | --- | --- |
| Modal capture and presentation | fa43694 | A bounded modal heartbeat continues the existing capture/analysis path during move, size, menus and settings. Nested and reentrant messages coalesce safely; unchanged silent snapshots are reused. Freeze stops presentation without stopping capture. Hidden timing improved, but physical long-press and laptop behavior are not established. |
| Bass-aware Waveform | 9759586 | Reuse the existing FFT and short history; Rainbow's low-band response shifts through red/deep red without replacing the original palette samples or other meters. New Waveform reverses by default except Frost; explicit old directions and Frost's white low end persist. Peak Hz and Tone are distinct. The old Ink ID migrates safely to Mono. |
| Gradient editor | f8cd179 | Shared or local 2–16 stops, position and color editing, HSV/hex, direction, preview, Cancel and Apply. Original palette IDs and legacy records remain valid; optional CSG1 is saved with the profile/preset transaction. Earlier physical trials verified editing, cancellation and restart. Later pointer-threshold improvements prevent a mere selection click from moving a stop. |
| Flexible dock tree | e2fed61, e5493b1 | Drag to center to swap, a pane/outer edge to split, or a seam to insert. Preview and commit use the same layout. DTR2 canonical tree and DTP1 view projection are distinct; removing an added meter restores earlier proportions, and intentionally narrow widths remain protected. Earlier real swap/edge/seam operations passed. Insertion initially squeezed new Waveform to about 75 px and was corrected by assisted placement; physical re-review of that corrected branch remained incomplete at this checkpoint. |
| Native controls/menu | c3e2211 | All eight meters are accessible from the main canvas; left/right context actions use current palette swatches, native controls and keyboard navigation. Timing controls are under Advanced. Mixed pointer gestures cannot open a second menu during a drag. The corrected actual Dark/Light palette popup showed all nine rows, real samples and selected checks; Escape and direct editor route worked on that candidate. |
| Media and contrast | 2ee8433 | Background Darkness starts at 50%, media opacity at 100%, independent of whole-window/Desktop opacity. PNG/GIF premultiplied alpha and opaque RGB32 video use one source-over composition; invalid media retains the valid background. Scope/Stereo new defaults are Mono while old explicit and shared palettes persist. Cached local contrast, hysteresis and limited outlines preserve signal geometry; RMS empty tracks are transparent while filled bars, peaks and calibrated readouts retain positions. BGD1 is a separate optional record. |
| Desktop experiment | E1R-v2 archived; Window-only safety gate in named preview | Owned topology checks, private renderer process/cleanup, monotonic mailbox, corrupt/stale input rejection, and 18-second small-trial safety deadline pass pure and owned hidden tests. They do not establish real Explorer embedding, physical icons/input/taskbar, Win+D or physical manual return. The real Desktop mode is unavailable in the new preview; the old installed executable is not replaced. |

### Using the normal Window

- At rest the canvas is graphs. Hover or keyboard focus reveals controls. Drag the caption to move, divider to resize, and graph body to dock or swap. Use the indicated preview before release; Cancel preserves the old layout. Free, edges/corners, pinning and Windows Snap are distinct.
- Meter visibility and detail settings are separate. The visualizer's No signal detected, Output not available and Display frozen states do not describe the playing application.
- Fixed uses stable gain: calibrated Waveform dB at 100% adds 0 dB; Live is a separate visual gain. RMS & Peak uses independent RMS and sample-peak measurement; dBFS is not LUFS or true peak. Peak Hz is the strongest spectral component, possibly a harmonic; Tone is a separate brightness estimate. Long Trace retains the separate bounded optional Windows history.
- Choose an image, GIF or video in Appearance. Darkness and media opacity affect only the media; transparent plot and whole-window opacity remain separate. Mono uses its theme without media and adaptive contrast over known media; an unknown backing uses two-tone outlines without claiming the physical wallpaper luminance was measured. In the archived Desktop experiment only, media opacity above zero composites over a known theme base; zero preserves the color key. This is not true partial-alpha blending over the physical wallpaper, and the safe preview cannot enter this mode.
- Twelve presets preserve shared/local palettes, canonical layout and optional projection/media records. Existing staged INI transactions copy the complete original, write supported records and publish atomically once. Unknown records and legacy keys are retained or rejected safely. Tested write/flush/replace faults retain the preceding complete bytes; power loss and third-party concurrent modification remain separate risks.

## Measured outcomes and limits

### Waveform reference

The supplied local clip was measured with fixed strong-low-frequency and high-frequency candidate masks; suspected speech/cuts were excluded from the primary comparison. Percentages are weighted shares of chromatic pixels, not all pixels.

| Configuration | Low-band red (incl. deep red) | Deep red | Orange | High-band cool | Red-run median |
| --- | ---: | ---: | ---: | ---: | ---: |
| Reference | 61.9% | 22.4% | 0.2% | 95.6% | 100 ms |
| Old Rainbow Peak Hz, reverse | 0.0% | 0.0% | 0.0% | 86.1% | 66.7 ms |
| New Rainbow Peak Hz, reverse | 54.65% | 27.46% | 0.0% | 86.65% | 150 ms |
| New Rainbow Tone, reverse | 54.93% | 27.60% | 0.0% | 86.37% | 150 ms |

The fixed Rainbow target passed, but the reference is not reproduced exactly: red in all ROI pixels is 23.12% versus 61.0%, and low-band red-dominant frame share is 53.17% versus 64.4%. Reference gain and waveform height are not known. Two later proposals were rejected because red-run median lengthened to 166.7 ms. Other palettes retain their intended colors. The same 1,518,592 stereo frames were used for the actual Blood FFT/native waveform comparison and later 950-frame regressions (multiple records per frame) were byte-identical to the accepted B2 output. This is not complete native viewport equality or an in-system listening test.

### Rendering and modal timing

H9 includes 20 independent A-B-B-A hidden runs and eight separate direct old-to-final hidden runs. A is A1R and B is the E1R-v2 test source; each arm has two short runs per condition, after one-second warm-up. Identical 48 kHz local PCM, 10 ms mock packets, same viewport and target cadence; no playback, physical input, actual WASAPI capture or display scan-out measurement. Exact pane geometry and some media/color defaults differ. Host load is not controlled; these are descriptive tests, and the worst run was retained.

| H9 condition | Completion p95 A→B | p99 A→B | Worst max A→B | Whole-host CPU A→B |
| --- | ---: | ---: | ---: | ---: |
| 960×560, 165 Hz target, normal | 6.728→6.705 ms | 8.185→7.199 ms | 242.859→89.937 ms | 0.8973→0.9549% |
| Same, hidden modal | 7.240→7.099 ms | 19.277→22.753 ms | 199.534→90.190 ms | 1.9633→1.2476% |
| 1920×1080, 60 Hz, no media | 17.264→17.802 ms | 17.683→42.064 ms | 18.030→239.024 ms | 0.9441→1.1394% |
| Same, cached PNG | 18.832→18.946 ms | 40.310→38.955 ms | 79.718→212.618 ms | 3.0437→1.9695% |
| Same, silent video | 21.409→23.881 ms | 32.985→38.856 ms | 106.450→234.800 ms | 3.3039→2.8711% |

All 28 runs completed with zero final mock packet loss; render schedule skips are separate from capture packet loss. Real MF worker swaps occurred in the four video runs (49/49 versus 48/49 swaps in four-second windows). Cached PNG work midpoint fell 5.728→3.975 ms and video 5.791→4.868 ms; CPU capacity share also decreased, but high-resolution tails became worse and video intervals over 20 ms increased 36→98. Separate E2 forced-dirty GDI tests show cached fullscreen improvement but forced large-still bitmap re-scaling remains around 100 ms in both versions.

Do not add the two experiments together as a cumulative result. Separate direct old-to-final comparison found hidden-modal p95 37.567→6.783 ms, maximum 263.645→11.137 ms and intervals over 20 ms 270→0. The CPU median increased 0.1519→3.8950% (final runs 0.8459% and 6.9441%). Normal p95 was essentially unchanged 6.732→6.727 ms. The modal scheduling mechanisms intentionally differ (16 ms timer versus 6 ms worker). The high CPU run may involve the harness's message-wait behavior, but its cause has not been established.

CPU is the capacity share of all 12 logical processors, not a one-core percentage. Final sampled peak working-set medians normal/modal/no-media/PNG/video were 19.13/17.78/23.44/33.12/55.59 MiB, or about 0.059/0.055/0.072/0.102/0.171% of physical host RAM. They include the harness and input buffers. Process GPU engine/memory counters were unavailable; GPU consumption and VRAM are **unknown, not zero**. Only three of 14 final runs met the one-percent whole-host CPU effort target. No universal 1% result or solution to the owner's physical stutter is claimed.

The owner's laptop, physical mixed-monitor 100/150/200% DPI, long-held mouse button, real WASAPI/timestamps, perceptual smoothness, high-refresh FPS, and physical storage power loss remain unverified.

## Experimental renderer safety and release boundary

The archived, unreleased experimental behind-icons design is not the former topmost overlay with icon-shaped holes. It requires a freshly verified single-monitor, raised desktop, matching session/desktop/PMv2, known Explorer identity and accurate work area. Unknown, competing or changed hosts fail closed. Main/control/tray remain top-level; only an owned nonactivating layered child is attached. The renderer is the same app in a restricted internal mode, in a single-process owned kill-on-close job assigned before resume. Two frame mailbox slots use nonblocking publication with a monotonic sequence in each private ticket; older frames cannot rewind the presented frame. Ineligible hosts, input uncertainty, lost recovery and stale renderer halt publication and remove the owned process/child. No shell private messages, Explorer restart, workspace/wallpaper modification or privilege bypass. Older saved Desktop requests open Window; no automatic attachment retry.

The G1/G2 gates passed: 609 pure policy checks, 28 actual offscreen-DIB mailbox checks and 46 owned native mock checks. The explicit process-local test flag COMPACT_DESKTOP_TEST_SMALL=1 limits the isolated test to a maximum 640×360 work-area region and a single absolute 18-second deadline, checked by parent and renderer. The owned mock found independent helper expiry at deadline +31 ms and a separately stalled helper stopped by the parent at deadline with a still-fresh 344 ms heartbeat. Owned process/child absence and logical nonactivation were verified; the fixture's normal main window was already hidden, so physical Window restoration was not measured. This is not a guarantee if the entire OS hangs.

**Release gate:** real G3/G4 remain unverified. A proper small-region trial requires explicit authorization, actual behind-icons order/labels/taskbar, input pass-through and manual Window return, plus owned cleanup. Timeout alone is not a physical interaction test. Only after a proper small trial and confirmed manual return can a separately authorized full-region trial proceed. If unavailable or unsafe, build and independently verify a default-safe Window configuration with real Desktop attachment disabled. Never reinstate the obstructive topmost workaround, imply that a disabled feature passed, or use an environment override to bypass a production safety gate. The experimental source and executable remain separately archived, not a release or routine-use binary.

**Historical Window-only configuration:** Preview-CS01Flow-safe.exe cannot attach to Explorer. The real shell adapter and renderer process/IPC implementation are absent from the production translation unit. No startup flag, preset, old Desktop bit, D key, toolbar, tray action, or internal renderer argument can enable it. The Placement segment and tray show Desktop unavailable; the toolbar is dimmed, and attempting the old shortcut/action shows a transient safety notice. Saved Desktop requests resolve to Window with existing settings and slots retained. Production rejects the internal renderer command before handle parsing and ordinary initialization. The experimental implementation remains restorable from an exact source archive and a verified full patch, outside Git. The current branch supports only explicitly compiled owned mock fixtures, with both COMPACT_UI_TEST and COMPACT_DESKTOP_MOCK_TEST defined; the adapter validates the test parent's process and class before starting and cannot discover the real shell.

This is a feature limitation, not a successful Wallpaper Engine-like implementation. The experimental E1R-v2 executable is held only as unverified test evidence. Do not run it on a real desktop or re-enable its entry points without new authorized physical G3/G4 acceptance. Core Window functions are retained. The independent native-session control surface could not establish whole-desktop order/input, visibility of a hidden main on return, or a measured stationary long-press interval. Real G3/G4 were not attempted. In particular, no topmost fallback with icon cut-outs is allowed.

## Build, isolate and verify

See [build prerequisites](build.md). From the repository root build a named preview instead of the normal binary:

    .\build.ps1 -Output native/Compact.exe -Test
    blood check
    blood test
    blood lint
    git diff --check

Use the installed Blood LLVM Clang and existing project build. Each native archive is rebuilt afresh. If a Windows stack-probe reference is emitted, only the matching installed compiler-rt object is linked after verifying symbol, target and architecture. A missing or mismatched runtime is a build failure; do not disable stack probes. Keep the signature gate and existing Apache-2.0 with LLVM Exceptions attribution unchanged.

The conventional full command also opens an interactive native smoke window. Run only with explicit authorization and an exclusive visible test surface:

    .\build.ps1 -Output Preview.exe -Test -TestUI

Compile-only success is not execution of -TestUI. The app is single-instance: a second ordinary launch can open settings on the current one. Test from an empty process-local LOCALAPPDATA and TEMP, separate Blood database where appropriate; resolve installed tool paths before overriding LOCALAPPDATA. A running ordinary app must not be interrupted or used as an isolated test. All recording/real interaction must stay inside the approved test surface.

The normal named build runs portable/audio history, layout, contrast, pure Desktop policies and Blood tests. The pure policies are not a real Desktop adapter. The dedicated production gate fixture tests/desktop_disabled.c is compiled with no UI/mock macro; it exercises owned hidden windows and rejects invalid internal arguments without invoking the actual app's startup, capture, profile or shell. The production binary's x64 PE imports and native object symbols contain no shell discovery, reparenting, private renderer process, job or inherited mapping entry points. CommandLineToArgvW remains solely to reject the internal invocation. The invalid mock-only macro configuration is rejected at compile time. Separate native fixtures include tests/experience.c, tests/dock_native.c, tests/menu_native.c, tests/background_native.c, tests/dock_profiles.c, tests/gradient_profiles.c, tests/palette_profiles.c, tests/profile_transactions.c, tests/modal_pulse.c, tests/desktop_mailbox.c, tests/desktop_mock.c and tests/desktop_disabled.c. Read the test source for its fixture path/manifest, compile with the existing native Windows libraries, run in isolated directories and keep separate write/read processes. The Desktop mock is compiled with its own manifest and uses only owned hidden windows; do not alter it into a real-shell test. The prior integrated candidate had 176 media, 454 experience, 1561 dock, 1245 menu, 87 background/preset migration, 63 legacy dock, 110 policy, 65 gradient, 58 spectral, 81 palette and 28 transaction checks, plus modal regression, passing. The final safe source recompiled and executed the same hidden suites: 176 media, 454 experience, 1561 dock, 1245 menu, 87 BGD1/legacy Desktop migration, 63 legacy dock, 110 DTP1/policy, 65 gradient, 58 spectral, 81 palette and 28 profile transactions passed, plus modal coalescing. The isolated owned mock and mailbox passed 46/46 and 28/28 on the mock-only source; this is not a physical Desktop test. All 24 separated profile write/read invocations exited successfully. The exact logs and source manifest are kept outside Git. At this stage the native UI fixture was only compiled. The later UI run passed after updating the fixture for the new dock layout. The final mailbox correction was subsequently independently rechecked. Re-run applicable tests on any final selected configuration; previous test results do not establish a later safety-gated binary is identical.

Optional COMPACT_FLOW_TRACE is a process-local, bounded new-file diagnostic (32,768 events, writes on clean exit). QPC draw events represent render completion rather than display scan-out. Preserve raw samples and failed runs; do not include audio, unrelated screen content or ordinary profile details in shared diagnostics.

## Final local handoff and rollback

1. Stage Compact.exe under native/ and run the Windows tests, including -TestUI, plus Blood check, test and lint. Verify product metadata and test the intended feature paths. Keep test data separate.
2. Back up the executable and settings outside Git and verify both hashes. Record the shortcut target. Close only the relevant running instance normally, preserving its latest settings. If no clean exit is possible, defer replacement.
3. Replace the normal executable atomically, preserve settings and shortcuts, then launch through the usual shortcut. Verify the running path, hash and responsiveness. Leave the app usable. If startup fails, restore the verified previous executable after exit. Preserve any changed settings before recovery.
4. Keep local integration separate from publication. Pushing, tagging and releasing require separate authorization. Keep the signed packaging guard and security checks intact.

The isolated Win32 UI regression now checks the canonical layout and actual controls. The legacy Desktop profile test checks the saved request and paired preset records without attaching to Explorer. The Window-only regression is compiled separately with COMPACT_DISABLED_TEST.

## Requirement and evidence index

The full request and supplied reference materials are not copied into this repository. The local project evidence folder retains the original scope and private inputs, not for redistribution. Model and reasoning settings of the individual contributors were not independently verified.

| Requirement | Evidence (in the separate project evidence folder) | Remaining gap |
| --- | --- | --- |
| A: stationary hold, movement, resize, menu and settings updates | A0/A1R reports; F0-show_qa evidence includes all 28 H9/direct runs, raw QPC schedules and mock capture counters | Actual held-button duration, laptop, real endpoint/display cadence; CPU target and heavy dirty/video tails not met consistently. |
| B: reference clip, bass response, palettes and custom gradient | B0/B2 reports and exact PCM/FFT comparison; B3 editor and physical/hidden evidence; B2-V rejected longer red persistence. | More diverse tracks, reference gain/geometry and physical listening/perception are not established. |
| C: two interactive layouts and native implementation | prototypes/DockTree.html and FlowBands.html; C0 headless 26/26 and before/after PNGs; C2/C2R exact geometry/packing and profile records. Native source and physical operations are separate evidence. | The corrected auto-placement still requires final physical sweep; simulated DPI is not actual mixed-monitor proof. |
| D: native themed controls and truthful audio terminology | prototypes/Controls.html and control PNGs; D1R2 native popup and theme evidence, B3/D1 pointer/keyboard reports. | Full end-to-end physical review of the final preview is not performed. |
| E: independent media/whole alpha and contrast; unobstructed Desktop | E2 native before/after BMPs (dark/light, texture, zero opacity), PNG/GIF/video decode and BGD1 fixtures. Archived E1R mock evidence, no real G3/G4. | Real behind-icons functionality is explicitly unavailable in the selected preview; actual wallpaper alpha, desktop input/taskbar and return are not verified. |
| F: verification, legacy preservation and handoff | F-cin_actor-evidence regression-exits.json, source manifest, PE resources/imports, transaction/profile logs, production gate, exact experiment source archive and patch. | Interactive final -TestUI not run, routine executable untouched, final release signing and second-device security verification remain separate. |

## Historical 0.1.3 diagnostic baseline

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
| 10. Final verification | 0.1.3 Alpha | Portable C and Blood, native UI smoke test, 432 hidden checks and 28 isolated transaction checks. Physical interaction remains a separate test. |


## Source map

| Area | Files |
| --- | --- |
| Settings, native palettes and stop editor | settings.h, settings_layout.h, settings_surface.h, controls.h, picker.h |
| Toolbar, docking and projected layout | quick.h, layout.h, placement.h, dock_tree.h, dock_visible.h, dock_policy.h |
| Capture, timing and rendering | windows.c, capture.h, modal_pulse.h, flow_trace.h, main.blood, audio_history.h, meter_core.h, dynamics.h, views.h |
| Media and contrast | media.h, contrast.h, mono_render.h, plot.h |
| Profile and optional records | windows.c, tools.h, options.h, dock_io.h, gradient_io.h, background_io.h |
| Experimental Desktop safety | desktop.h, desktop_native.h, desktop_policy.h |
| Build, signatures and boundaries | build.ps1, package-windows.ps1, tests/windows_ui.c, tests/desktop_mock.c, tests/desktop_mailbox.c |
