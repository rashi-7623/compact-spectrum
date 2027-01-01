# Windows experience checks

Start at the [development checkpoint](windows-development.md). These are targets and regression scenarios. A description here does not establish that the current build passes. The [diagnostic baseline](windows-development.md#diagnostic-baseline) reports measured gaps. Product and design summaries live in [PRODUCT](../PRODUCT.md) and [DESIGN](../DESIGN.md).

## How to use this record

1. **Accept unstructured input.** The owner can dictate a long, mixed-language request with examples and self-corrections. Do the breakdown yourself. Capture each independently observable outcome, its motivation, constraints, things to preserve and questions to answer. For multi-part work, keep a short working table and share the order of work. An isolated edit can go straight to its check.
2. **Resolve changes explicitly.** Apply the latest specific direction to the named meter, mode or action. Retain unaffected requirements. Separate requests from hypotheses, references, past implementation choices and ideas on hold. A previous completion report, release or permission for a single action does not establish acceptance or ongoing permission.
3. **Work in dependency order.** Handle one outcome at a time. Group changes only when they need to be implemented and tested together. Add follow-ups to the table as they arrive and revisit affected results. Continue through authorized tasks without waiting for routine approvals. If blocked, record the gap and continue independent work.
4. **Reproduce, implement and verify each outcome.** Record relevant build, profile, signal, scale, size and input route. Identify the shared cause before adding another exception. Repeat the same gesture or passage under matching conditions in the Windows build. Include a previously working case. For a recurrent miss, add a failing test or a repeatable manual scenario with visible pass criteria. Make small local commits after verification.
5. **Review interactions.** After related changes, a repeated complaint or before release, check the combined behavior against the original request and later corrections. For example, after enlarging the caption, verify both window movement and first-pane dragging. For a new control, trace both UI entry points through state, rendering, help, save, reload and reset.
6. **Close every row.** Give each request a result, evidence and remaining uncertainty. Distinguish observed, failed, untested, deferred and superseded. Keep subjective approval open until received. On interruption carry unfinished rows and the next reproduction into the checkpoint. Update this record in place when direction changes. Keep personal evidence outside Git.

Choose review depth by risk. When recommending reasoning effort, use Low for exact cosmetic edits, Medium for routine implementation and High for cross-system debugging or integration reviews. Recommend a change only when it would materially help. Continue with the active setting. Task boundaries do not change the model setting.

| Request or correction | Preserve / supersedes | Reproduction and pass condition | Result and evidence | Remaining |
| --- | --- | --- | --- | --- |
| Example only: scroll all pages | Preserve visible help | Reach last row from a numeric field on a short panel, then return to first | Untested | Wheel, keyboard, touchpad |

## Canvas

- The graph fills the window at rest. Keep only useful thin, legible Hz and dB markings. Reveal compact monochrome essentials on hover anywhere or Tab. Keep the pin, desktop switch, fit and placement actions easy to reach at top left. Keep minimize, maximize/restore and close small and distinct at top right.
- A single row replaces the old expand/More experiment. Avoid bulky boxes, circles behind each button and spacing or opacity sliders on the graph. Right-click each meter, including RMS and Long trace, for quick local changes and its full settings. Check the target after reordering.
- Freeze a signal. Compare idle, hover, press, focus, popup and dismissal. The window, plot, divisions, grid and data coordinates must stay put. Verify a known tone against frequency marks. Test the narrowest supported strip and a large window. Pair with **Layout**, **Levels** and **Placement**.

## Settings

- Keep the liked meter icons and beginner explanations. Each meter needs a visible switch separate from its detail page. Keep basic controls obvious and advanced tuning reachable. Give shared options one value and a discoverable route from the place a listener looks first. Try finding Grid from Spectrum, changing it and checking Layout.
- On **every** overflowing page, reach the last row and return to the top with wheel, scrollbar, Page Up/Down, Home/End and focus navigation. Repeat above sliders and numeric editors. Scrolling must not silently edit values. Check a short panel, touchpad and 100%, 150% and 200% scaling. Keep heading, navigation, help and Done reachable. Verify hit targets after scroll, resize and switching pages.
- Hover without clicking, then focus by keyboard. The footer must explain **that control on that meter**, including direction, units and audible or visual consequences. Check repeated names such as Gain and Fill. Explain Linear amplitude vs dB, Log/Linear/Mel frequency spacing, Fixed/Live, Peak Hz/Tone and all level timing controls. Suppress routine saving chatter and surface actual failures.
- Use optically centered familiar icons, real switches and aligned values. Use sun/moon, grid and scale symbols where they aid recognition. Keep neutral surfaces, restrained accents and softly rounded controls. Avoid bright selection text, colored side stripes and decorative dashboard clutter. Retain perceptible eased state transitions with immediate response and reduced motion. Compare a short capture, including the first and last frames.

## Color

- Preserve Ember (also called amber) for the shared default. Spectrum maps local loudness to hue, with a bright loud end. Signal runs quiet green to loud red. Keep a filled contour and line/bars choices. Equal tones at different frequencies and equal frequencies at different levels separate Level from Frequency. Opacity alone cannot demonstrate hue.
- Test shared and overridden palettes through Settings **and** right-click. Use a consistent themed editor, vivid pink to lime, optional midpoint, reverse, restore shared, cancel and reload. Put custom editing at an end of the choices. Check actual rendered intermediate colors. Test changing shared Rainbow with a local Level override and an unrelated meter visible. Treat automatic remapping as a decision to review.
- Distinguish rainbow by position, time, strongest frequency or tone. Check near-black neutral dark, light, opaque, transparent and media backgrounds. Preserve contrast including dark ink on light and white lows. Spectrogram silence should merge into the background. Inspect seams and high-energy detail on both themes. Keep the liked Ember heat appearance. Pair with **Waveform** and **Levels**.

## Waveform

- Preserve the joined stereo envelope, L above and R below one center rule. Test left-only, right-only, both, silence and a short impulse. Keep readable movement and roughly half-height ordinary passages with headroom. Preserve the shape of abrupt peaks.
- The default color request changed from loudness to **Peak Hz**. For the Frost ramp, low is white and high is deep blue-violet. Keep Spectrum independent. Compare a fixed-frequency level sweep, an equal-level frequency sweep, a mix with a stronger harmonic and a stereo split. Old columns retain their own audio features. The strongest FFT peak can be a harmonic.
- The stream-inspired rainbow uses a separate brightness estimate (Tone). Keep Level and Time available. Do not infer the reference DSP from a video. Compare the source and app at matching scale and motion. The separate long horizontal trace belongs under **Scopes**. Check **Scale** before tuning gain.

## Scale

- New profiles start Fixed with Linear waveform amplitude. A 100% trace should retain the useful size formerly labeled 1000%. A calibrated dB view at 100% adds 0 dB. Respect existing records. Never change playback level.
- Fixed means stable visual gain. Hold one history column constant while a distant full-scale transient enters and leaves. Measure the old column, scope and other views for rescaling. Test default and boosted sensitivity separately. Preserve headroom without shrinking the entire history.
- Live is optional across all meters. Use a recent average of short peaks in dB, bounded and eased. Avoid chasing every beat, silence pumping, sudden size changes and flattened loud tips. Test silence, sustained quiet, an abrupt loud phrase, recovery and a one-block impulse at the same settings. Compare Fixed vs Live per meter including VU, levels and Long trace. Preserve raw readings. Timing defaults are tuning choices.

## Levels

- RMS & Peak is a compact, movable, resizable pair of vertical L/R bars. Retain the preferred slim appearance, dB units, peak marker and palette matching. Preserve static gradients alongside optional whole-bar color driven separately by each channel. Hide L/R when small and reclaim the space. Check hover controls never cover, collapse or shorten the bars.
- Test solo, first/middle/last and a narrow side pair in all layouts. Include an 800 x 104 three-row column with levels first. Reorder, resize, hover, maximize, restore and reload. Pair with **Layout**.
- A responsive meter must show meaningful movement on music. Compare quiet and limited passages at the **same bar height**. Log RMS and marker travel in pixels, clipping, rise after a step and fall after silence. Compare 100% vs 320% sensitivity, short vs long RMS/peak windows, then slow vs fast rise and decay, one variable at a time. Check left and right independently. Do not infer success from the presence of sliders or accept a two-pixel change without listening and viewing.
- Separate measurement windows, smoothing and display sensitivity in the help. Preserve the calibrated linear dB view at 100%. Disclose adaptive behavior at higher sensitivity and check it against **Scale**. Leave the subjective response open until auditioned.

## Scopes

- The recurring choppiness report was corrected to **Stereo scope**. Preserve the liked stereo spread and trail. Test mono, hard-panned, opposite phase and real music. Compare synchronized motion and sound, repeated frames, discontinuities, persistence and latency. Test **Oscilloscope** separately for a stable trigger, long centered trace and readable contrast.
- **Long trace** is the separate wide, signed waveform on the right of Stream. Compare shape, visible duration, fill, channel, gain, alignment and color. Measure actual duration at 44.1, 48 and 96 kHz. Include 192 kHz and verify 150 and 180 ms with the extended 34,560-frame history. Check the effective duration on fallback to the short buffer.
- Aim for display-paced, lightweight rendering. Do not reintroduce a low frame-rate selector. Measure frame intervals and sample advance, inspect visible motion and compare identical passages under drag, resize, scrolling, popup menus, media and settings interaction. A 60 fps recording cannot prove high-refresh pacing. Verify the shipped Blood callback in the full host.

## Layout

- Use the top grab region to move the window, the pane body to dock at edges, insert between panes or swap at the center, and dividers to resize. Preserve a forgiving grab area **and** a usable body in the first row. Check native hit testing before sending button messages.
- Exercise tiles, row and column with one, three, four and eight meters. Swap a middle meter, move levels away from the trailing edge, resize adjacent panes independently, toggle visibility and reload. Check width/height, order, hit zones and absence of overlap at minimum width and height. Repeat after changing display scale. Pair with **Canvas** and **Placement**.

## Placement

- Width fit, app placement, Windows Snap and desktop mode are distinct. Keep the liked placement shortcuts. Check the icon grid on the canvas and in Settings for Free, four edges and four corners on each monitor. Verify work area, pin, free bounds and release by dragging.
- On Windows 11 drag to the top for system layouts and maximize, hover over Maximize for the flyout, then restore. Exercise dragging while snapped, display disconnect, physical mixed DPI, taskbar moves and restart. Check capture continuity during shell loops.
- Separate desktop and window settings. The earlier taskbar overlap idea was withdrawn. Keep icons usable and protect the taskbar. Enter desktop mode, close Settings, show desktop, minimize other windows and recover **without clicking through the graph**. Check visible actions, tray, shortcut, D where focused and Ctrl+Alt+M. Confirm exit and return to the prior window.

## Profiles

- Test clean launch separately from upgrades. Preserve the preferred four plots plus compact levels, Ember and local waveform choices, existing meter IDs, bindings, placement and calibration. Back up settings before migration tests. Use disposable copies. Compare before/after values and restore the original environment.
- Exercise the first and last of 12 slots, rename or overwrite where supported, cancel, relaunch, restore and reset. Include an older preset without workspace data, partial records, old default-like values and intentional custom values. Check Stream changes to the active layout without losing saved work. Verify what happens on write failure.
- Use default output loopback, including silence, device changes, 20 Hz to 20 kHz within Nyquist, gate, dB range and peak hold. Test transparent strips over moving content and opaque still, animated and video backgrounds. Check file chooser, unsupported codecs, missing files, looping and teardown. Keep background playback silent.

## Delivery

Keep the Windows host separate from portable Blood and C measurement code. Preserve dormant ports until the Windows experience is approved. Keep changes readable and avoid unrelated rewrites. Leave speculative features such as signal generation on hold. Keep repository content and UI in English. Prototypes and design references need native validation.

For explicitly requested publication only, check the intended remote, author and tag identities, reachable history, license, concise download instructions, release text, workflows, package metadata and extracted archives. Test a clean install and compare downloaded hashes. Keep local evidence and private information out of the distribution. Preserve earlier repositories and avoid merging superseded history.
