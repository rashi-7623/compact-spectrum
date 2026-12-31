// Diagnostic checks for behavior users can observe. No capture, playback, profile or visible windows.
#define COMPACT_UI_TEST
#include "../windows.c"

static int failures, checks;
static void expect(const char *id, int ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", id);
    failures += !ok;
    checks++;
}

static int heightAt(int x) {
    int hits = 0;
    for (int y = 0; y < plot.bottom; y++)
        hits += plot.data[y * plot.stride + x] != 0;
    return hits;
}

static void fixedWave(void) {
    // Two draws of the same history column. Only a distant block changes.
    static uint32_t pixels[200 * 100];
    plot = (Plot){.data = pixels, .stride = 200, .right = 200, .bottom = 100};
    style.waveMs = 1000;
    historyReset(&audioHistory, 48000);
    for (int i = 0; i < 200; i++) historyPush(&audioHistory, (Block){.high = {.1, 0}});
    activePaint = WAVEFORM;
    drawWaveform(0, 0, 200, 100, 0);
    int before = heightAt(20);
    memset(pixels, 0, sizeof pixels);
    audioHistory.blocks[199].high[0] = 1;
    drawWaveform(0, 0, 200, 100, 0);
    printf("Fixed: unchanged left sample before/after impulse = %d/%d px\n", before, heightAt(20));
    expect("Scale: Fixed history stays still", before > 0 && before == heightAt(20));
    expect("Wave: white lows, violet highs", waveInk(20, .5, 0) == 0xffffff &&
           waveInk(20000, .5, 0) == pixelValue(0x5140be));
    expect("Wave: Peak Hz independent of level and time",
           waveInk(440, .1, .05) == waveInk(440, 1, .95) &&
           waveInk(440, .1, .05) != waveInk(4400, .1, .05));
    plot = (Plot){0};
}

static void colors(void) {
    unsigned pink = rgb8(236, 0, 165), lime = rgb8(100, 255, 104);
    Paint p = {CUSTOM, 0, {pink, lime, pink}};
    double h, sat, value;
    toHsv(vivid(.5, pink, 0, lime, 0), &h, &sat, &value);
    expect("Color: vivid shared interpolation", sat > .58 && value > .91);
    toHsv(sampleStop(CUSTOM, .25, &p), &h, &sat, &value);
    printf("Local pink/lime halfway: saturation %.3f, value %.3f\n", sat, value);
    // Same fixture and lower bounds as the existing shared ramp test in meter_core.c.
    expect("Color: vivid local interpolation", sat > .58 && value > .91);
    work.paint[SPECTRUM] = p;
    style.map = 0;
    mapPalette(RAINBOW - 1);
    expect("Color: shared Rainbow preserves local Level mapping", style.map == 0);
    mapPalette(defaults.palette);
    work = INITIAL_WORKSPACE;
    activePaint = MODE_COUNT;
}

static void help(void) {
    tab = TUNE;
    tune = LONG_TRACE;
    measureSheet();
    int gain = 0, fill = 0;
    for (int i = 0; i < rowCount(); i++) {
        Row row = rowAt(i);
        if (row.value != &work.traceGain && row.value != &work.traceFill) continue;
        hoveredRow = i;
        const char *hint = panelHint();
        printf("Long trace > %s: %s\n", row.title, hint);
        int relevant = *hint && !strstr(hint, "spectrogram") && !strstr(hint, "Point to a control");
        if (row.value == &work.traceGain) gain = relevant;
        else fill = relevant;
    }
    expect("Settings: Long trace Gain help", gain);
    expect("Settings: Long trace Fill help", fill);
    hoveredRow = -1;
}

static void levelSettings(void) {
    tab = TUNE;
    tune = LEVELS;
    measureSheet();
    const char *first = rowCount() ? rowAt(0).title : "";
    printf("RMS & Peak first detail control: %s\n", first);
    expect("Levels: Sensitivity is the first detail control",
           rowCount() && rowAt(0).value == &work.sensitivity);
    hoveredRow = 0;
    focused = -1;
    const char *hint = panelHint();
    expect("Levels: Sensitivity explains calibration and travel vs timing",
           strstr(hint, "calibrated") && strstr(hint, "travel") && strstr(hint, "not timing"));
    int timing = 0;
    for (int i = 1; i < rowCount(); i++) {
        Row row = rowAt(i);
        hoveredRow = i;
        hint = panelHint();
        if (row.value == &style.rmsTime) timing += strstr(hint, "Fast response") != NULL;
        if (row.value == &dynamics.peakMs) timing += strstr(hint, "release") != NULL;
        if (row.value == &dynamics.riseMs) timing += strstr(hint, "immediate") != NULL;
        if (row.value == &dynamics.decayDb) timing += strstr(hint, "Sensitivity") != NULL;
    }
    expect("Levels: timing controls explain windows, rise, decay and quick response", timing == 4);
    hoveredRow = -1;
}
static void compactLayout(int width, double factor) {
    dpi = factor;
    opt.zoom = 100;
    fonts();
    int w = px(width), h = px(104);
    // Use the real hit-test handler on a hidden client. Do not send synthetic
    // button messages directly to regions that Windows routes to the caption.
    window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, w, h, NULL, NULL, NULL, NULL);
    if (!window) {
        expect("Layout: hidden window created", 0);
        return;
    }
    layout.shape = DOWN;
    mode = LEVELS;
    options = (Options){.extra = {WAVEFORM + 1, SPECTRUM + 1}};
    selectMeters();
    arrange(w, h);
    int draggable = 0;
    for (int y = panes[0].top; y < panes[0].bottom; y++) {
        POINT p = {width == 265 ? px(164) : w / 2, y}, screen = p;
        ClientToScreen(window, &screen);
        if (dividerAt(p) < 0 && action(p.x, y, w) < 0 &&
            proc(window, WM_NCHITTEST, 0, MAKELPARAM(screen.x, screen.y)) == HTCLIENT)
            draggable++;
    }
    printf("First pane in %dx%d column: %d draggable rows\n", w, h, draggable);
    expect("Layout: top meter can be moved", draggable > 0);
    expect("Layout: column fixture has levels first", meterCount == 3 && meterList[0] == LEVELS);
    historyReset(&audioHistory, 48000);
    for (int i = 0; i < 4800; i++) historySample(&audioHistory, (double[]){.25,.25});
    work.sensitivity = 100;
    expect("Levels: halfway on the calibrated dB scale",
           fabs(levelPosition(style.rmsFloor * .5) - .5) < 1e-6);
    style.rmsPeaks = 0;
    style.rmsStyle = 1;
    // A solid color isolates bar geometry from gradient changes.
    work.paint[LEVELS] = (Paint){MONO};
    static double db[4096];
    modalFrame = 1;
    for (int single = 0; single < 2; single++) {
        if (single) {
            layout = (Arrangement){0};
            options = standard;
            selectMeters();
        }
        int heights[2] = {0};
        for (int on = 0; on < 2; on++) {
            expanded = on;
            repaint = resetGraph = 1;
            meter_draw(db, 4096, 0);
            GdiFlush();
            if (!plot.data || plot.stride != w) {
                expect("Layout: expected render surface", 0);
                break;
            }
            // Sample the right bar outside both button groups.
            int x = px(width == 265 ? 166 : 600);
            for (int y = 0; y < panes[0].bottom; y++)
                heights[on] += (plot.data[y * plot.stride + x] & 0xffffff) == pixelValue(WHITE);
        }
        printf("Constant RMS (%s): %d/%d lit pixels before/during hover\n",
               single ? "solo" : "column", heights[0], heights[1]);
        expect(single ? "Levels: solo bar height stable on hover" : "Levels: top bar visible on hover",
               heights[0] > 0 && heights[1] == heights[0]);
    }
    releaseChrome();
    releaseCanvas();
    DestroyWindow(window);
}

// Local fake WASAPI packets exercise the real capture and normal render-read
// path, without connecting to the system's audio endpoint.
static float fixturePacket[16384];
static UINT32 fixtureFrames;
static HRESULT STDMETHODCALLTYPE fixtureGet(IAudioCaptureClient *self, BYTE **data, UINT32 *frames, DWORD *flags,
                                             UINT64 *devicePosition, UINT64 *qpcPosition) {
    (void)self; (void)devicePosition; (void)qpcPosition;
    if (!fixtureFrames) return AUDCLNT_S_BUFFER_EMPTY;
    *data = (BYTE *)fixturePacket;
    *frames = fixtureFrames;
    *flags = 0;
    fixtureFrames = 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE fixtureRelease(IAudioCaptureClient *self, UINT32 frames) {
    (void)self; (void)frames;
    return S_OK;
}
static IAudioCaptureClientVtbl fixtureMethods = {.GetBuffer = fixtureGet, .ReleaseBuffer = fixtureRelease};
static IAudioCaptureClient fixtureCapture = {&fixtureMethods};
static void fixtureFeed(int first, int count) {
    fixtureFrames = count;
    for (int i = 0; i < count; i++) {
        fixturePacket[2 * i] = .05 * sin(6.283185307 * (first + i) * 440 / 44100);
        fixturePacket[2 * i + 1] = .06 * sin(6.283185307 * (first + i) * 703 / 44100);
    }
}
static void frozenStereo(void) {
    static double raw[16384], snapshot[16384], fft[16384], saved[16384];
    static uint32_t pixels[400 * 100], reference[4][400 * 100];
    window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 400, 100, NULL, NULL, NULL, NULL);
    expect("Stereo: hidden test client", window != NULL);
    if (!window) return;
    locked = expanded = paused = 0;
    opt = defaults;
    opt.grid = opt.labels = opt.meters = 0;
    activePaint = mode = STEREO;
    options = standard;
    style = automatic;
    work = INITIAL_WORKSPACE;
    display = FIXED_DISPLAY;
    trace = snapshot;
    ring = raw;
    cursor = 0;
    traceEnd = captureEnd = 0;
    traceFrames = 8192;
    rate = displayRate = 44100;
    checkAt = UINT64_MAX;
    channels = 2;
    fp = 1;
    capture = &fixtureCapture;
    historyReset(&audioHistory, rate);
    fixtureFeed(0, traceFrames);
    meter_read(fft, 16384);
    expect("Stereo: initial snapshot matches received timeline", captureEnd == 8192 && traceEnd == captureEnd);
    memcpy(saved, trace, sizeof saved);
    plot = (Plot){.data = pixels, .stride = 400, .right = 400, .bottom = 100};
    const double peaks[] = {.05, .06};
    paused = 1;
    for (int view = 0; view < 4; view++) {
        style.stereoView = view;
        memset(pixels, 0, sizeof pixels);
        drawStereo(0, 0, 400, 100, 0, peaks, 0);
        memcpy(reference[view], pixels, sizeof pixels);
    }
    for (int pass = 1; pass <= 2; pass++) {
        fixtureFeed(8192 + 441 * (pass - 1), 441);
        meter_read(fft, 16384);
        frameTime += 10;
        expect("Stereo: capture progresses while snapshot stays frozen",
               captureEnd == 8192 + 441 * pass && traceEnd == 8192 && !memcmp(saved, trace, sizeof saved));
        int differing = 0;
        for (int view = 0; view < 4; view++) {
            style.stereoView = view;
            memset(pixels, 0, sizeof pixels);
            drawStereo(0, 0, 400, 100, 0, peaks, 0);
            for (int i = 0; i < 400 * 100; i++) differing += pixels[i] != reference[view][i];
        }
        printf("Frozen stereo: %d captured frames later, four projections differ by %d pixels\n",
               441 * pass, differing);
        expect("Stereo: frozen pixels exactly stable in all four projections", differing == 0);
    }
    // When the endpoint changes during Freeze, its counter can restart. It
    // must not change the displayed snapshot's phase, even after a new packet.
    captureEnd = 0;
    fixtureFeed(1, 441);
    meter_read(fft, 16384);
    memset(pixels, 0, sizeof pixels);
    drawStereo(0, 0, 400, 100, 0, peaks, 0);
    expect("Stereo: capture clock reset cannot change frozen pixels",
           captureEnd == 441 && traceEnd == 8192 && !memcmp(reference[3], pixels, sizeof pixels));
    // Resume with both FFT and the trace requested. FFT and trace snapshots
    // share identical ordered interleaved samples across a wrapped ring.
    paused = 0;
    mode = SPECTRUM;
    options = (Options){.extra = {STEREO + 1}};
    fixtureFeed(442, 441);
    int fresh = meter_read(fft, 16384);
    expect("Stereo: resume publishes new samples and clock together",
           fresh == 44100 && captureEnd == 882 && traceEnd == captureEnd &&
           memcmp(saved, trace, sizeof saved) != 0 && !memcmp(trace, fft, sizeof fft));
    expect("Stereo: latest wrapped ring sample and channel order preserved",
           trace[16382] == (double)fixturePacket[880] && trace[16383] == (double)fixturePacket[881]);
    // A view-only trace snapshot is the path shared with modal timer draws.
    fixtureFeed(883, 441);
    pollAudio(16384);
    snapshotTrace(NULL, 16384);
    expect("Stereo: common ring snapshot publishes its current clock", captureEnd == 1323 &&
           traceEnd == captureEnd && trace[16382] == (double)fixturePacket[880] &&
           trace[16383] == (double)fixturePacket[881]);
    capture = NULL;
    ring = trace = NULL;
    traceFrames = rate = displayRate = 0;
    checkAt = lastPacket = 0;
    opt = defaults;
    style = automatic;
    options = standard;
    plot = (Plot){0};
    DestroyWindow(window);
    window = NULL;
}
// Dense canvases must display signal, not just the toolbar or separators.
// Prime the heat history before freezing: a freshly frozen spectrogram has
// no signal by design and would otherwise give a false blank-pane failure.
static double denseTrace[16384], denseDb[4096];
static void denseSignal(void) {
    historyReset(&audioHistory, 48000);
    trace = denseTrace;
    traceFrames = 8192;
    traceEnd = 144000;
    rate = displayRate = 48000;
    for (int i = 0; i < 4096; i++) denseDb[i] = -39 + 18 * sin(i * .031);
    for (int i = 0; i < 144000; i++) {
        double t = i / 48000., amp = .2 + .12 * sin(13 * t) + .3 * exp(-25 * fmod(t, .33));
        double v[2] = {amp * sin(t * 2761), amp * .78 * sin(t * 4417 + .9)};
        historySample(&audioHistory, v);
        if (i >= 144000 - 8192) memcpy(trace + (i - 144000 + 8192) * 2, v, sizeof v);
    }
    uint32_t sample = 0;
    plot = (Plot){.data = &sample, .stride = 1, .right = 1, .bottom = 1};
    paused = 0;
    frameTime = clockMs();
    for (int j = 0; j <= 40; j++) {
        frameTime += style.heatSpeed * 16;
        drawSpectrogram(0, 0, 1, 1, denseDb, 4096);
    }
    plot = (Plot){0};
    paused = 1;
}
static int clientTarget(POINT p, int w) {
    if (action(p.x, p.y, w) >= 0) return 0;
    POINT q = p;
    ClientToScreen(window, &q);
    return proc(window, WM_NCHITTEST, 0, MAKELPARAM(q.x, q.y)) == HTCLIENT;
}
static int paneTarget(int i, int w) {
    RECT a = panes[i];
    for (int y = a.top; y < a.bottom; y++)
        for (int x = a.left + 1; x < a.right; x += max(1, (a.right - a.left) / 16)) {
            POINT p = {x, y};
            if (paneAt(p) == i && dividerAt(p) < 0 && clientTarget(p, w)) return 1;
        }
    return 0;
}
static int dividerTarget(int i, int w) {
    Divider d = dividers[i];
    RECT a = d.strip;
    for (int y = max(0, a.top); y < a.bottom; y++)
        for (int x = max(0, a.left); x < min(w, a.right); x += max(1, (a.right - a.left) / 32)) {
            POINT p = {x, y};
            if (dividerAt(p) == i && clientTarget(p, w)) return 1;
        }
    return 0;
}
static int dividerVisible(int i, int w, int h, int on) {
    RECT a = dividers[i].strip;
    uint32_t ink = pixelValue(RGB(29, 29, 29));
    if (dividers[i].axis) {
        int y = (a.top + a.bottom) / 2;
        if (y < 0 || y >= h) return 0;
        for (int x = a.left; x < a.right; x++) {
            if (on && y < px(37) && (x < px(217) || x >= w - px(96))) continue;
            if (on && y >= px(37) && y < px(65) && x < px(280)) continue;
            if ((plot.data[(size_t)y * w + x] & 0xffffff) == ink) return 1;
        }
    } else {
        int x = (a.left + a.right) / 2;
        if (x < 0 || x >= w) return 0;
        for (int y = a.top; y < a.bottom; y++) {
            if (on && y < px(37) && (x < px(217) || x >= w - px(96))) continue;
            if (on && y >= px(37) && y < px(65) && x < px(280)) continue;
            if ((plot.data[(size_t)y * w + x] & 0xffffff) == ink) return 1;
        }
    }
    return 0;
}
static int captionHeight(int w, int h) {
    int best = 0;
    for (int x = px(5); x < w - px(5); x++) {
        int run = 0;
        for (int y = px(5); y < min(h, px(60)); y++) {
            POINT p = {x, y}, q = p;
            ClientToScreen(window, &q);
            int caption = action(x, y, w) < 0 && dividerAt(p) < 0 &&
                          proc(window, WM_NCHITTEST, 0, MAKELPARAM(q.x, q.y)) == HTCAPTION;
            run = caption ? run + 1 : 0;
            best = max(best, run);
        }
    }
    return best;
}
static int visibleSignal(RECT cell, int w, int on) {
    // Exclude separator lines, reference grid, app background and toolbar.
    // At rest toolbar exclusion is unnecessary. On hover, count only the
    // guaranteed exposed part of each pane regardless of cursor position.
    uint32_t bg = pixelValue(RGB(10, 10, 10)), grid = pixelValue(RGB(29, 29, 29));
    int count = 0;
    for (int y = cell.top + 1; y < cell.bottom; y++)
        for (int x = cell.left + 1; x < cell.right; x++) {
            if (on && y < px(37) && (x < px(217) || x >= w - px(96))) continue;
            // The transient tooltip appears below the left toolbar.
            if (on && y >= px(37) && y < px(65) && x < px(280)) continue;
            uint32_t value = plot.data[(size_t)y * plot.stride + x] & 0xffffff;
            count += value != bg && value != grid;
        }
    return count;
}
static void denseLayout(int shape, int count, int logicalH, double factor) {
    opt = defaults;
    opt.zoom = 100;
    opt.grid = 0;
    style = automatic;
    display = FIXED_DISPLAY;
    dynamics = DEFAULT_DYNAMICS;
    work = INITIAL_WORKSPACE;
    dpi = factor;
    fonts();
    int w = px(600), h = px(logicalH);
    window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, w, h, NULL, NULL, NULL, NULL);
    if (!window) {
        expect("Dense layout: hidden client", 0);
        return;
    }
    meterCount = count;
    for (int j = 0; j < count; j++) meterList[j] = j;
    commitOrder();
    layout = (Arrangement){.shape = shape};
    modalFrame = 1;
    keyboardTools = showHandle = locked = 0;
    denseSignal();
    int geometry = 1, body = 0, dividersOK = 0, captionOK = 0, lit[2] = {0}, rules[2] = {0};
    RECT before[MAX_PANES];
    for (int on = 0; on < 2; on++) {
        expanded = on;
        repaint = resetGraph = 1;
        meter_draw(denseDb, 4096, 1);
        GdiFlush();
        if (!plot.data || plot.stride != w || canvasHeight != h) {
            geometry = 0;
            break;
        }
        if (!on) {
            memcpy(before, panes, sizeof before);
            captionOK = captionHeight(w, h) >= (shape == DOWN ? px(8) : max(1, px(8) - 1));
            for (int j = 0; j < count; j++) body += paneTarget(j, w);
            for (int j = 0; j < dividerCount; j++) dividersOK += dividerTarget(j, w);
        } else if (memcmp(before, panes, sizeof before)) {
            geometry = 0;
        }
        for (int j = 0; j < dividerCount; j++) rules[on] += dividerVisible(j, w, h, on);
        for (int j = 0; j < count; j++) {
            int pixels = visibleSignal(panes[j], w, on);
            if (pixels > 0) lit[on]++;
            else printf("  no exposed signal: mode %s, hover %d\n", modes[meterList[j]], on);
        }
    }
    printf("Dense shape=%d count=%d H=%d scale=%.1f: signal idle/hover %d/%d, body %d, divider %d/%d, rules %d/%d\n",
           shape, count, logicalH, factor, lit[0], lit[1], body, dividersOK, dividerCount, rules[0], rules[1]);
    expect("Dense layout: all signals at rest", lit[0] == count);
    expect("Dense layout: every signal exposed on hover", lit[1] == count);
    expect("Dense layout: all bodies, dividers and caption reachable",
           body == count && dividersOK == dividerCount && dividerCount == count - 1 && captionOK);
    expect("Dense layout: separator pixels at rest and hover", rules[0] == dividerCount && rules[1] == dividerCount);
    expect("Dense layout: pane geometry unchanged on hover", geometry);

    if (shape == DOWN && count == 8 && logicalH == 104) {
        // Move the compact stereo bars into the first pane, then move its
        // separator by one logical pixel. Neither gesture removes a body.
        swapPanes(0, LEVELS);
        arrange(w, h);
        int at = panes[0].bottom;
        dragSplit = dividerAt((POINT){w / 2, at});
        if (dragSplit >= 0) moveDivider((POINT){w / 2, at + px(1)});
        dragSplit = -1;
        arrange(w, h);
        int reachable = 1;
        for (int j = 0; j < count; j++) reachable &= paneTarget(j, w);
        expect("Dense column: reordered levels and moved divider keep bodies",
               meterList[0] == LEVELS && panes[0].bottom > at && reachable);
        work.paint[LEVELS] = (Paint){MONO};
        work.sensitivity = 100;
        style.rmsPeaks = 0;
        style.rmsStyle = 1;
        int bars[2] = {0}, all[2] = {0};
        for (int on = 0; on < 2; on++) {
            expanded = on;
            resetGraph = repaint = 1;
            meter_draw(denseDb, 4096, 1);
            GdiFlush();
            for (int y = 0; y < panes[0].bottom; y++)
                bars[on] += (plot.data[(size_t)y * w + px(430)] & 0xffffff) == pixelValue(WHITE);
            for (int j = 0; j < count; j++) all[on] += visibleSignal(panes[j], w, on) > 0;
        }
        printf("  dense reordered levels: lit heights %d/%d px, signals %d/%d\n",
               bars[0], bars[1], all[0], all[1]);
        expect("Dense column: first level bar stays lit at constant height", bars[0] > 0 && bars[0] == bars[1]);
        expect("Dense column: every signal drawn after reorder/resize", all[0] == count && all[1] == count);
    }
    releaseChrome();
    releaseCanvas();
    DestroyWindow(window);
    window = NULL;
    paused = 0;
}
// The large matrix checks images and all target categories. Also sample
// contiguous target extents in the minimum-width layouts, where a single
// reachable pixel would not be a useful drag target.
static void denseHitGeometry(int shape, int width, int logicalH, int count, double factor) {
    opt = defaults;
    opt.zoom = 100;
    layout = (Arrangement){.shape = shape};
    work = INITIAL_WORKSPACE;
    dpi = factor;
    fonts();
    int w = px(width), h = px(logicalH);
    window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, w, h, NULL, NULL, NULL, NULL);
    if (!window) {
        expect("Dense hit map: hidden client", 0);
        return;
    }
    meterCount = count;
    for (int j = 0; j < count; j++) meterList[j] = j;
    commitOrder();
    arrange(w, h);
    int captions = captionHeight(w, h), body = 0, divider = 0, topWidths[2] = {0}, topHeights[2] = {0};
    for (int i = 0; i < count; i++) {
        RECT a = panes[i];
        int height = 0, widthRun = 0;
        // Decile samples match the independent QA probe, not lucky pixels.
        for (int j = 1; j <= 9; j++) {
            int x = a.left + (a.right - a.left) * j / 10, run = 0;
            for (int y = a.top; y < a.bottom; y++) {
                POINT p = {x, y};
                run = paneAt(p) == i && dividerAt(p) < 0 && clientTarget(p, w) ? run + 1 : 0;
                height = max(height, run);
            }
        }
        body += height > 0;
        if (i < 2) {
            topHeights[i] = height;
            for (int y = a.top; y < a.bottom; y++) {
                int run = 0;
                for (int x = a.left; x < a.right; x++) {
                    POINT p = {x, y};
                    run = paneAt(p) == i && dividerAt(p) < 0 && clientTarget(p, w) ? run + 1 : 0;
                    widthRun = max(widthRun, run);
                }
            }
            topWidths[i] = widthRun;
        }
    }
    for (int i = 0; i < dividerCount; i++) divider += dividerTarget(i, w);
    toolStripGeometry(w);
    int buttons = 1;
    for (int i = 0, n = narrowStrip ? 5 : 7; i < n; i++) {
        int x = (toolLeft(i, w) + toolRight(i, w)) / 2;
        buttons &= action(x, px(21), w) == toolAt(i);
    }
    printf("Hit map W%d H%d shape%d count%d scale%.1f: caption %dpx, bodies %d/%d, dividers %d/%d, first bodies %dx%d %dx%d\n",
           width, logicalH, shape, count, factor, captions, body, count, divider, dividerCount,
           topWidths[0], topHeights[0], topWidths[1], topHeights[1]);
    expect("Dense hit map: continuous caption and all bodies/dividers",
           captions >= (shape == DOWN ? px(8) : max(1, px(8) - 1)) && body == count && divider == dividerCount);
    expect("Dense hit map: all hover tools retain reachable centers", buttons);
    if (shape == TILES && width == 265 && logicalH == 104) {
        expect("Dense grid: both first-row body lanes are usable",
               topWidths[0] >= px(8) && topHeights[0] >= px(8) &&
               topWidths[1] >= px(8) && topHeights[1] >= px(8));
    }
    if (width == 800) {
        RECT lane;
        expect("Normal canvas: default caption and toolbar geometry", !compactCaptionLane(&lane) && !splitTools);
    }
    DestroyWindow(window);
    window = NULL;
}
int main(void) {
    SetProcessDPIAware();
    QueryPerformanceFrequency(&frequency);
    opt = defaults;
    style = automatic;
    display = FIXED_DISPLAY;
    fixedWave();
    colors();
    help();
    levelSettings();
    frozenStereo();
    for (int step = 2; step <= 4; step++) {
        compactLayout(800, step * .5);
        compactLayout(265, step * .5);
    }
    for (int n = 6; n <= 8; n++)
        for (int i = 0; i < 3; i++)
            for (int q = 2; q <= 4; q++)
                denseLayout(DOWN, n, (int[]){104, 127, 128}[i], q * .5);
    for (int shape = TILES; shape <= ACROSS; shape++)
        for (int q = 2; q <= 4; q++) denseLayout(shape, 8, 104, q * .5);
    for (int q = 2; q <= 4; q++) {
        denseHitGeometry(DOWN, 600, 104, 8, q * .5);
        denseHitGeometry(DOWN, 265, 104, 8, q * .5);
        denseHitGeometry(TILES, 265, 104, 8, q * .5);
        denseHitGeometry(ACROSS, 265, 104, 8, q * .5);
        denseHitGeometry(DOWN, 800, 300, 3, q * .5);
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
