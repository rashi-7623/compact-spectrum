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
    int entry = -1, visibleTiming = 0;
    for (int i = 1; i < rowCount(); i++) {
        if (rowAt(i).kind == ADVANCED) entry = i;
        visibleTiming += advancedRow(rowAt(i));
    }
    expect("Levels: timing collapsed behind Advanced", entry > 0 && !visibleTiming);
    focused = entry;
    panelKey(VK_RETURN);
    expect("Levels: Advanced expands in place", advancedOpen[LEVELS] && focused == entry);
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
    focused = entry; panelKey(VK_RETURN);
    expect("Levels: Advanced collapses without losing the header", !advancedOpen[LEVELS] && focused == entry);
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
            RECT bars = nativePlotRect(0,w);
            int x = bars.left + (bars.right-bars.left)*3/4;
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
static ULONG STDMETHODCALLTYPE fixtureReleaseInterface(IAudioCaptureClient *self) {
    (void)self;
    return 1;
}
static IAudioCaptureClientVtbl fixtureMethods = {
    .Release = fixtureReleaseInterface, .GetBuffer = fixtureGet, .ReleaseBuffer = fixtureRelease};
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
// Verify the native Windows long history with the same isolated packet source.
static float traceFixtureValue(int sample, int channel) {
    return (float)(((sample * (channel ? 3 : 1) + (channel ? 31 : 1)) % 31789 + 1) / 32768.);
}
static void traceFixtureFeed(int first, int count, int zero) {
    fixtureFrames = count;
    for (int i = 0; i < count; i++)
        for (int c = 0; c < 2; c++)
            fixturePacket[2 * i + c] = zero ? 0 : traceFixtureValue(first + i, c);
}
static void longHistory(void) {
    static double raw[16384], snapshot[16384], fft[16384];
    static double extended[LONG_TRACE_CAPACITY * 2], extendedRing[LONG_TRACE_CAPACITY * 2],
                  saved[LONG_TRACE_CAPACITY * 2];
    static uint32_t pixels[600 * 100];
    window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 600, 100, NULL, NULL, NULL, NULL);
    expect("Long trace: hidden client", window != NULL);
    if (!window) return;
    opt = defaults;
    opt.meters = opt.grid = opt.labels = 0;
    display = FIXED_DISPLAY;
    work = INITIAL_WORKSPACE;
    style = automatic;
    mode = LONG_TRACE;
    options = (Options){.extra = {SPECTRUM + 1}};
    trace = snapshot;
    ring = raw;
    longTrace = extended;
    longRing = extendedRing;
    traceFrames = 8192;
    locked = expanded = paused = 0;
    checkAt = UINT64_MAX;
    channels = 2;
    fp = 1;
    capture = &fixtureCapture;
    for (int k=0;k<5;k++) {
        rate = displayRate = (int[]){44100,48000,96000,192000,384000}[k];
        cursor = captureEnd = traceEnd = quietSamples = 0;
        wasSilent = silent = 0;
        memset(raw, 0, sizeof raw);
        resetLongHistory();
        historyReset(&audioHistory, rate);
        // More than a full extended buffer, and unequal packet sizes crossing
        // both ring boundaries. Verify every copied stereo sample independently.
        const int total = LONG_TRACE_CAPACITY + 7381;
        for (int at=0;at<total;) {
            int count = min(3001,total-at);
            traceFixtureFeed(at,count,0);
            meter_read(fft,16384);
            at += count;
        }
        int capacity = min(LONG_TRACE_CAPACITY, rate * 180 / 1000);
        int actual = min(capacity, rate * 150 / 1000);
        int mismatches = 0;
        for(int i=0;i<capacity;i++)
            for(int c=0;c<2;c++)
                mismatches += longTrace[2*i+c] != (double)traceFixtureValue(total-capacity+i,c);
        printf("Long trace at %d Hz: max=%d, actual150=%d (%.3f ms), %d sample mismatches\n",
               rate, longTraceFrames, traceSpan(longTraceFrames,longTraceRate,150),
               traceSpan(longTraceFrames,longTraceRate,150)*1000./rate,mismatches);
        expect("Long trace: correct max span, wrap and L/R sample order",
               longTraceFrames==capacity && longTraceRate==rate && !mismatches &&
               traceSpan(longTraceFrames,longTraceRate,150)==actual);
        int shortMismatch = 0;
        for(int i=0;i<8192;i++)
            for(int c=0;c<2;c++)
                shortMismatch += trace[2*i+c] != (double)traceFixtureValue(total-8192+i,c);
        expect("Long trace: short FFT and scope samples unchanged",
               traceFrames == 8192 && captureEnd == total && traceEnd == total &&
               !shortMismatch && !memcmp(trace,fft,sizeof fft));
    }
    tab=TUNE; tune=LONG_TRACE; measureSheet();
    for(int i=0;i<rowCount();i++) if(rowAt(i).value==&work.traceMs) hoveredRow=i;
    const char *hint=panelHint();
    printf("Long trace cap help: %s\n",hint);
    expect("Long trace: setting discloses effective high-rate cap", strstr(hint,"90.0 ms")!=NULL);
    hoveredRow=-1;
    // Freeze even when the Long trace pane has been hidden. Its current
    // ring is captured at the freeze event and then never overwritten.
    rate=displayRate=192000;
    resetLongHistory();
    cursor=captureEnd=traceEnd=0;
    memset(raw,0,sizeof raw);
    mode=SPECTRUM; options=standard;
    traceFixtureFeed(11,4500,0); meter_read(fft,16384);
    toggle(3);
    int oldFrames=longTraceFrames,oldRate=longTraceRate;
    memcpy(saved,longTrace,sizeof saved);
    mode=LONG_TRACE;
    traceFixtureFeed(4511,441,0); meter_read(fft,16384);
    expect("Long trace: freeze snapshots hidden pane and retains data",
           paused && oldFrames==34560 && oldRate==192000 && !memcmp(saved,longTrace,sizeof saved));
    disconnect(); rate=48000; capture=&fixtureCapture;
    traceFixtureFeed(73,240,0);meter_read(fft,16384);
    expect("Long trace: rate reset does not affect frozen snapshot",
           longTraceFrames==oldFrames && longTraceRate==oldRate && !memcmp(saved,longTrace,sizeof saved));
    toggle(3);
    traceFixtureFeed(313,240,0);meter_read(fft,16384);
    int wrong=0;
    for(int i=0;i<8640;i++)for(int c=0;c<2;c++) {
        double ref=i<8160?0:(double)traceFixtureValue(73+i-8160,c);
        wrong+=longTrace[2*i+c]!=ref;
    }
    expect("Long trace: resume from reset zero-pads prehistory without stale samples",
           !paused && longTraceRate==48000 && longTraceFrames==8640 && !wrong);
    // At high sample rate, short silence arrives first; the longer pane
    // must still advance until its final silent window is published.
    rate=displayRate=192000; resetLongHistory(); cursor=captureEnd=traceEnd=0;
    memset(raw,0,sizeof raw); silent=wasSilent=0;
    traceFixtureFeed(0,8192,0);meter_read(fft,16384);
    traceFixtureFeed(0,8192,1);meter_read(fft,16384);
    int still=0;
    for(int i=0;i<longTraceFrames*2;i++) still+=longTrace[i]!=0;
    expect("Long trace: older signal remains after short ring silence", silent && still>0);
    for(int i=0;i<4;i++){traceFixtureFeed(0,8192,1);meter_read(fft,16384);}
    int remaining=0;
    for(int i=0;i<longTraceFrames*2;i++) remaining+=longTrace[i]!=0;
    expect("Long trace: independent silence flush reaches the displayed buffer",
           silent && wasSilent && !remaining && !longDirty);
    // Signed extrema older than 8192 frames must remain visible in 150 ms.
    plot=(Plot){.data=pixels,.stride=600,.right=600,.bottom=100};
    activePaint=LONG_TRACE;
    work.traceMs=150;work.traceGain=100;work.traceFill=1;opt.grid=0;
    int len=28800,base=longTraceFrames-len;
    longTrace[(base+len/5)*2]=.9;
    longTrace[(base+len*2/5)*2+1]=-.6;
    for(int c=0;c<4;c++) {
        work.traceChannel=c;memset(pixels,0,sizeof pixels);
        drawLongTrace(0,0,600,100,0x202020);
        int high=pixels[30*600+120]!=0,low=pixels[64*600+240]!=0;
        expect("Long trace: signed past extrema and channel selection",
               high==(c==0||c==1||c==3) && low==(c==0||c==2||c==3));
    }
    memset(longTrace,0,sizeof extended);
    for(int fill=0;fill<2;fill++)for(int grid=0;grid<2;grid++) {
        work.traceFill=fill;work.traceChannel=0;opt.grid=grid;memset(pixels,0,sizeof pixels);
        drawLongTrace(0,0,600,100,0x202020);
        int wrongPixels=0;
        for(int i=0;i<600*100;i++)wrongPixels+=pixels[i]!=(grid&&i/600==50?0x202020:0);
        expect("Long trace: silent center only uses the muted grid", !wrongPixels);
    }
    capture=NULL;ring=trace=longRing=longTrace=NULL;
    traceFrames=longTraceFrames=longTraceRate=rate=displayRate=0;
    checkAt=lastPacket=0;opt=defaults;options=standard;style=automatic;work=INITIAL_WORKSPACE;
    plot=(Plot){0};
    DestroyWindow(window);window=NULL;
}
static int findSetting(const int *value, int kind) {
    for(int i=0;i<rowCount();i++) {
        Row r=rowAt(i);
        if(value ? r.value==value : r.kind==kind)return i;
    }
    return -1;
}
static void settingsContinuity(void) {
    HWND oldWindow=window,oldPanel=panel,oldInput=input;
    window=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,600,104,NULL,NULL,NULL,NULL);
    panel=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,652,900,NULL,NULL,NULL,NULL);
    input=CreateWindowW(L"EDIT",L"",WS_CHILD,0,0,84,30,panel,NULL,NULL,NULL);
    expect("Settings: isolated hidden main/panel/editor", window&&panel&&input);
    if(!window||!panel||!input) return;
    opt=defaults;work=INITIAL_WORKSPACE;style=automatic;display=FIXED_DISPLAY;dynamics=DEFAULT_DYNAMICS;
    locked=0;panelScale=1;panelHeight=900;scrollY=0;tab=PLACEMENT;dock.anchor=FREE;
    measureSheet();
    int positions[5];
    const int *values[]={&dock.depth,NULL,&opt.width,&opt.height,&opt.opacity};
    for(int k=0;k<5;k++)positions[k]=rowY(findSetting(values[k],SIZES))+15;
    for(int a=0;a<9;a++) {
        dock.anchor=a;measureSheet();
        int same=1,available=0;
        for(int k=0;k<5;k++){
            int i=findSetting(values[k],SIZES);if(i<0){same=0;continue;}
            same&=positions[k]==rowY(i)+15 && hintAt(205,positions[k])==i;
            int should=k==0?edgeDock():k==4||a==FREE;
            same&=rowEnabled(rowAt(i))==should;
            available+=rowEnabled(rowAt(i));
            if(!should){
                int width=opt.width,height=opt.height,opacity=opt.opacity,depth=dock.depth;
                panelClick(205,positions[k]);focused=i;panelKey(VK_RIGHT);
                panelKey(VK_RETURN);setValue(rowAt(i),33);
                same&=width==opt.width&&height==opt.height&&opacity==opt.opacity&&depth==dock.depth&&focused==i&&editing<0;
            }
        }
        printf("Placement anchor%d: enabled %d/5, opacity %d, stable row locations %d\n",a,available,opt.opacity,same);
        expect("Settings: fixed placement block and disabled input across every snap",same);
    }
    dock.anchor=FREE;
    // Reproduced old Free Window size -> corner Opacity hit at this x.
    opt.opacity=100;dock.anchor=TOP_RIGHT;measureSheet();panelClick(205,positions[1]);
    panelClick(205,338); // Original vulnerable Free-size / corner-Opacity coordinate.
    expect("Settings: old corner overlap click no longer changes opacity",opt.opacity==100);
    dock.anchor=FREE;
    // Test all genuine native popup structures, without displaying them.
    for(int id=0;id<MODE_COUNT;id++){
        mode=id;options=standard;selectMeters();
        HMENU m=createMeterMenu(id);char first[96]={0},main[96]={0},colorTitle[96]={0},sizeTitle[96]={0};
        GetMenuStringA(m,0,first,sizeof first,MF_BYPOSITION);
        GetMenuStringA(m,8,main,sizeof main,MF_BYCOMMAND);
        GetMenuStringA(m,2,colorTitle,sizeof colorTitle,MF_BYPOSITION);
        GetMenuStringA(m,9,sizeTitle,sizeof sizeTitle,MF_BYCOMMAND);
        HMENU sub=GetSubMenu(m,2);Row target=primaryMeterRow(id);
        char expectedPalette[48];paletteLabel(id,expectedPalette,sizeof expectedPalette);
        int good=m&&sub&&strstr(first,id==LEVELS?"RMS && Peak":modes[id])&&strstr(main,target.title)&&
                 strstr(colorTitle,expectedPalette)&&strstr(sizeTitle,"sizes");
        if(sub)good&=!!(GetMenuState(sub,10+work.paint[id].palette,MF_BYCOMMAND)&MF_CHECKED)==!emberMap(id);
        printf("Menu %d: %s | %s | %s | %s\n",id,first,main,colorTitle,sizeTitle);
        destroyMeterMenu(m);
        expect("Settings: each meter menu names target, primary value, palette and layout",good);
        openPage(TUNE,id);focusSetting(target.value,VALUE);
        expect("Settings: each primary menu route focuses the same control",focused>=0&&rowAt(focused).value==target.value);
        Paint before[MODE_COUNT];memcpy(before,work.paint,sizeof before);
        int shared=opt.palette;
        repaint=0;activePaint=id;uint32_t orig=color(.42);
        int next=before[id].palette==FROST?ICE:FROST;
        applyMeterMenu(id,10+next);uint32_t changedColor=color(.42);
        int neighbors=1;
        for(int n=0;n<MODE_COUNT;n++)if(n!=id)neighbors&=!memcmp(before+n,work.paint+n,sizeof(Paint));
        expect("Settings: context color applies immediately to only its meter",
               repaint&&work.paint[id].palette==next&&opt.palette==shared&&neighbors&&orig!=changedColor);
        work.paint[id]=before[id];
        activePaint=MODE_COUNT;
    }
    // Every page and expanded timing row must remain reachable with a short
    // settings viewport. Repeat logical geometry under three display scales.
    for(int s=2;s<=4;s++){
        panelScale=s*.5;panelHeight=320;
        int all=1;
        for(int p=0;p<TAB_COUNT+MODE_COUNT;p++){
            tab=p<TAB_COUNT?p:TUNE;tune=p<TAB_COUNT?0:p-TAB_COUNT;advancedOpen[tune]=1;
            scrollY=0;measureSheet();int count=rowCount();
            for(int i=0;i<count;i++){showItem(i);int y=rowY(i)+15;
                all&=y>=listTop()&&y<listBottom()&&hintAt(205,y)==i;}
            panelKey(VK_HOME);all&=focused==0&&scrollY==0;
            panelKey(VK_END);all&=focused==count-1&&scrollY==scrollMax();
            advancedOpen[tune]=0;
        }
        expect("Settings: short page reachability, Home/End, expanded timing",all);
    }
    panelScale=1;tab=TUNE;tune=LEVELS;scrollY=0;measureSheet();
    int first=findSetting(&work.sensitivity,VALUE);work.sensitivity=100;
    editRow=rowAt(first);editing=first;SetWindowTextA(input,"145");
    panelProc(panel,WM_MOUSEWHEEL,MAKEWPARAM(0,(WORD)-120),MAKELPARAM(100,100));
    expect("Settings: wheel cancels numeric draft and scrolls without changing value",
           work.sensitivity==100&&editing==-1&&scrollY>0);
    editRow=rowAt(first);editing=first;SetWindowTextA(input,"160");
    handleEdit(input,WM_KEYDOWN,VK_ESCAPE,0);
    expect("Settings: Escape cancels numeric draft",work.sensitivity==100&&editing==-1);
    editRow=rowAt(first);editing=first;SetWindowTextA(input,"180");
    handleEdit(input,WM_KEYDOWN,VK_RETURN,0);
    expect("Settings: Enter commits numeric draft",work.sensitivity==180&&editing==-1);
    // Both the scrollbar track and thumb are scrolling, not a value commit.
    scrollY=0;editRow=rowAt(first);editing=first;SetWindowTextA(input,"199");
    panelClick(475,listBottom()-4);
    int bottomScroll=scrollY;
    expect("Settings: scrollbar track cancels draft before focus changes",
           work.sensitivity==180&&editing==-1&&bottomScroll>0&&scrollDrag>=0);
    panelProc(panel,WM_MOUSEMOVE,0,MAKELPARAM(641,listTop()+2));
    expect("Settings: scrollbar drag changes only scroll position",
           work.sensitivity==180&&scrollY<bottomScroll&&editing==-1);
    panelProc(panel,WM_LBUTTONUP,0,0);
    scrollY=0;editRow=rowAt(first);editing=first;SetWindowTextA(input,"201");
    panelClick(475,listTop()+4);
    expect("Settings: scrollbar thumb cancels draft even before motion",
           work.sensitivity==180&&editing==-1&&scrollDrag>=0);
    panelProc(panel,WM_LBUTTONUP,0,0);
    scrollY=0;editRow=rowAt(first);editing=first;SetWindowTextA(input,"190");
    int dynamic=findSetting(&dynamics.reactiveBars,VALUE),reactive=dynamics.reactiveBars;
    panelClick(420,rowY(dynamic)+15);
    expect("Settings: ordinary control click commits draft as before",
           work.sensitivity==190&&editing==-1&&dynamics.reactiveBars!=reactive);
    tab=LAYOUT;measureSheet();hoveredRow=findSetting(&opt.labels,VALUE);focused=-1;
    expect("Settings: label help covers hover axes and persistent roomy RMS readouts",
           strstr(panelHint(),"L/R")&&strstr(panelHint(),"measured dBFS")&&strstr(panelHint(),"needs no hover"));
    tab=METERS;hoveredRow=focused=-1;paused=0;capture=NULL;rate=0;
    expect("Settings: missing output is not described as silence",strstr(panelHint(),"Output capture unavailable")!=NULL);
    capture=&fixtureCapture;rate=48000;silent=1;lastPacket=GetTickCount64();
    expect("Settings: connected silence is not playback state",strstr(panelHint(),"No signal detected")!=NULL&&strstr(panelHint(),"playback state unknown")!=NULL);
    silent=0;
    expect("Settings: received signal state",strstr(panelHint(),"Signal detected")!=NULL);
    paused=1;
    expect("Settings: pause described as display frozen",strstr(panelHint(),"Display frozen")!=NULL&&strstr(panelHint(),"playback unchanged")!=NULL);
    capture=NULL;rate=paused=0;lastPacket=0;
    DestroyWindow(input);DestroyWindow(panel);DestroyWindow(window);
    window=oldWindow;panel=oldPanel;input=oldInput;
    opt=defaults;work=INITIAL_WORKSPACE;style=automatic;display=FIXED_DISPLAY;dynamics=DEFAULT_DYNAMICS;
    panelScale=1;panelHeight=570;tab=METERS;focused=hoveredRow=-1;scrollY=0;
}
static int menuBitmapMatches(HMENU menu, UINT id, Paint selected) {
    MENUITEMINFOA info={.cbSize=sizeof info,.fMask=MIIM_BITMAP|MIIM_DATA|MIIM_FTYPE};
    DIBSECTION dib={0};
    if(!GetMenuItemInfoA(menu,id,FALSE,&info)||info.hbmpItem||!(info.fType&MFT_OWNERDRAW))return 0;
    MenuItemVisual *v=visualItem(info.dwItemData);
    if(!v||!v->ramp||GetObject(v->ramp,sizeof dib,&dib)!=sizeof dib||!dib.dsBm.bmBits)return 0;
    int stride=dib.dsBm.bmWidthBytes/4,w=dib.dsBm.bmWidth,h=dib.dsBm.bmHeight;
    int edge=max(1,(int)round(dpi)),count=w-2*edge;
    const uint32_t *pixels=dib.dsBm.bmBits;
    Paint prior=work.paint[WAVEFORM];int previous=activePaint;
    work.paint[WAVEFORM]=selected;activePaint=WAVEFORM;
    int same=1;
    for(int x=0;x<count;x++){
        uint32_t want=pixelValue(color(x/(double)(count-1)));
        same&=pixels[(h/2)*stride+x+edge]==(0xff000000|want);
    }
    same&=pixels[0]==(0xff000000|pixelValue(rampFrame()));
    work.paint[WAVEFORM]=prior;activePaint=previous;
    return same;
}
static void paletteSamples(void) {
    HWND originalPanel=panel;
    panel=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,652,610,NULL,NULL,NULL,NULL);
    expect("Color: hidden preview/picker target",panel!=NULL);
    if(!panel)return;
    opt=defaults;style=automatic;work=INITIAL_WORKSPACE;display=FIXED_DISPLAY;
    panelScale=dpi=1;opt.palette=ICE-1;
    gradientClearAll(); gradientPreviewClose(); gradientOpaque=0;
    BITMAPINFO bi={0};bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),140,-40,1,32,BI_RGB};
    uint32_t *bits=NULL;HBITMAP sample=CreateDIBSection(NULL,&bi,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    HDC oldDC=dc;dc=CreateCompatibleDC(NULL);SelectObject(dc,sample);SetBkMode(dc,TRANSPARENT);
    DWORD gdiBefore=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for(int light=0;light<2;light++){
        opt.light=light;
        for(int reverse=0;reverse<2;reverse++){
            work.paint[WAVEFORM]=(Paint){FROST,reverse};
            int colorsOK=1,menusOK=1;
            for(int paint=0;paint<PAINT_COUNT;paint++){
                work.paint[WAVEFORM]=(Paint){paint,reverse,{rgb8(250,70,20),rgb8(25,220,180),rgb8(70,40,255)}};
                activePaint=WAVEFORM;
                paintRamp(WAVEFORM,10,10,92,14);GdiFlush();
                int count=90;
                for(int i=0;i<count;i++)
                    colorsOK&=bits[17*140+11+i]==pixelValue(color(i/(double)(count-1)));
                colorsOK&=bits[10*140+10]==pixelValue(rampFrame())&&activePaint==WAVEFORM;
            }
            work.paint[WAVEFORM]=(Paint){FROST,reverse};
            HMENU m=createPaintMenu(WAVEFORM);
            for(int paint=0;paint<INK;paint++) if(paint!=CUSTOM) {
                Paint expected=selectPaint(WAVEFORM,work.paint[WAVEFORM],paint,0);
                menusOK&=menuBitmapMatches(m,10+paint,expected);
            }
            menusOK&=GetMenuState(m,10+INK,MF_BYCOMMAND)==(UINT)-1;
            menusOK&=GetMenuState(m,2,MF_BYCOMMAND)==(UINT)-1;
            menusOK&=menuBitmapMatches(m,3,(Paint){RAINBOW,1});
            menusOK&=menuBitmapMatches(m,4,(Paint){FROST});
            destroyMeterMenu(m);
            expect("Color: actual settings ramp pixels match renderer and neutral borders",colorsOK);
            expect("Color: native menu palettes match renderer pixels in both themes/reverse",menusOK);
        }
    }
    DWORD gdiAfter=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    printf("Palette menu GDI count before/after %lu/%lu\n",(unsigned long)gdiBefore,(unsigned long)gdiAfter);
    expect("Color: palette menu bitmaps released after native menu disposal",gdiAfter==gdiBefore);
    opt.light=0;activePaint=WAVEFORM;work.paint[WAVEFORM]=(Paint){FROST,0};
    expect("Color: Frost specified white through purple endpoints",
           pixelValue(color(0))==0xffffff&&pixelValue(color(1))==0x5140be);
    work.paint[WAVEFORM].reverse=1;
    expect("Color: Frost reversed endpoints",pixelValue(color(0))==0x5140be&&pixelValue(color(1))==0xffffff);
    // Renderer and current preview use the fixed Ember map when selected;
    // the native Use shared action deliberately switches to Palette mode.
    work.paint[SPECTROGRAM]=(Paint){SHARED};style.heatMap=0;activePaint=SPECTROGRAM;
    char labelText[48];paletteLabel(SPECTROGRAM,labelText,sizeof labelText);
    expect("Color: spectrogram Ember map preview matches its actual ramp",
           !strcmp(labelText,"Ember map")&&displayedRamp(SPECTROGRAM,0)==ember(0)&&
           displayedRamp(SPECTROGRAM,.5)==ember(.5)&&displayedRamp(SPECTROGRAM,1)==ember(1));
    pickerBegin(SPECTROGRAM,0);
    int emberDraft=gradientDraft.value.count==7;
    for(int i=0;i<512;i++)emberDraft&=pickerRampColor(i/511.)==ember(i/511.);
    pickerClose(0);
    expect("Color: Ember spectrogram draft begins from displayed ramp and cancel preserves map",
           emberDraft&&emberMap(SPECTROGRAM));
    applyMeterMenu(SPECTROGRAM,10+SHARED);
    expect("Color: choosing shared activates actual palette map",
           style.heatMap&&displayedRamp(SPECTROGRAM,0)==color(0));
    // The fixed map ignores a dormant shared orientation. A direction-only
    // edit retains the displayed palette (fixed map explicitly becomes Ember).
    for(int local=0;local<2;local++)for(int reverse=0;reverse<2;reverse++){
        int selected=local?FROST:SHARED, expected=local?FROST:EMBER;
        work.paint[SPECTROGRAM]=(Paint){selected,reverse};style.heatMap=0;activePaint=SPECTROGRAM;
        HMENU menu=createPaintMenu(SPECTROGRAM);
        expect("Color: orientation and legacy Ink absent from the popup",
               GetMenuState(menu,2,MF_BYCOMMAND)==(UINT)-1&&
               GetMenuState(menu,10+INK,MF_BYCOMMAND)==(UINT)-1);
        destroyMeterMenu(menu);
        Paint prior=work.paint[SPECTROGRAM];
        expect("Color: stale reverse command rejected without changing selected map",
               !applyMeterMenu(SPECTROGRAM,2)&&!style.heatMap&&
               !memcmp(&prior,&work.paint[SPECTROGRAM],sizeof prior));
        pickerBegin(SPECTROGRAM,0);
        pickerClose(1);
        expect("Color: unedited Apply preserves stock palette and fixed-map state",
               !style.heatMap&&!memcmp(&prior,&work.paint[SPECTROGRAM],sizeof prior));
        pickerBegin(SPECTROGRAM,0);
        int desired=local?!reverse:1;
        pickerKey('R');
        int exact=gradientDraft.reverse==desired;
        for(int i=0;i<512;i++){
            double t=i/511.;
            COLORREF wanted=sampleStop(expected,rampIndex(t,desired)/511.,&prior);
            exact&=pickerRampColor(t)==wanted;
        }
        pickerClose(1);
        exact&=style.heatMap&&work.paint[SPECTROGRAM].palette==expected&&
            work.paint[SPECTROGRAM].reverse==desired;
        for(int i=0;i<512;i++){
            double t=i/511.;
            COLORREF wanted=sampleStop(expected,rampIndex(t,desired)/511.,&work.paint[SPECTROGRAM]);
            exact&=displayedRamp(SPECTROGRAM,t)==wanted&&color(t)==wanted;
        }
        expect("Color: editor direction-only retains authored full ramp and exact applied pixels",exact);
    }
    // Default direction is per meter and chosen palette; a legacy/manual
    // direction is retained when simply selecting the same palette again.
    int directions=1;
    for(int meter=0;meter<MODE_COUNT;meter++)for(int paint=0;paint<INK;paint++){
        work.paint[meter]=(Paint){paint==FROST?ICE:FROST,1};
        directions&=applyMeterMenu(meter,10+paint);
        int want=meter==WAVEFORM&&paint!=FROST;
        directions&=work.paint[meter].palette==paint&&work.paint[meter].reverse==want;
        work.paint[meter].reverse=!want;
        directions&=applyMeterMenu(meter,10+paint)&&work.paint[meter].reverse==!want;
        Paint before=work.paint[meter];
        directions&=!applyMeterMenu(meter,10+INK)&&!memcmp(&before,&work.paint[meter],sizeof before);
    }
    expect("Color: every selectable palette has correct per-meter new direction and preserves same-palette manual direction",directions);
    int sharedOK=1, gateOK=1;
    activePaint=WAVEFORM;
    dynamics.waveInk=BY_FREQUENCY;
    for(int global=0;global<7;global++){
        opt.palette=global;
        work.paint[WAVEFORM]=(Paint){FROST};
        applyMeterMenu(WAVEFORM,10+SHARED);
        sharedOK&=work.paint[WAVEFORM].reverse&&effectivePalette(work.paint[WAVEFORM])==global+1;
        gateOK&=waveBassApplicable()==(global+1==RAINBOW);
    }
    for(int paint=1;paint<INK;paint++){
        work.paint[WAVEFORM]=(Paint){paint,1,{rgb8(20,40,60),rgb8(70,90,110),rgb8(120,140,160)}};
        for(int ink=0;ink<4;ink++){
            dynamics.waveInk=ink;
            int on=paint==RAINBOW&&(ink==BY_FREQUENCY||ink==BY_BRIGHTNESS);
            gateOK&=waveBassApplicable()==on;
            if(!on)for(int k=0;k<16;k++)
                gateOK&=candidateWaveInk(70+k*100,.5,k/15.,.9,.8)==waveInk(70+k*100,.5,k/15.);
        }
    }
    expect("Color: every valid shared palette follows new Waveform direction",sharedOK);
    expect("Color: Rainbow Peak Hz/Tone enhancement only; other palette/mode colors exactly unchanged",gateOK);
    dynamics=DEFAULT_DYNAMICS;
    Workspace legacy=INITIAL_WORKSPACE;
    for(int i=0;i<MODE_COUNT;i++)legacy.paint[i]=(Paint){INK,i&1,{123,456,789}};
    Workspace expected=legacy;
    for(int i=0;i<MODE_COUNT;i++)expected.paint[i].palette=MONO;
    int migration=validWorkspace(legacy);
    migrateWorkspaceInk(&legacy);
    expect("Color: legacy Ink IDs migrate only the palette field (all other bytes unchanged)",
           migration&&validWorkspace(legacy)&&!memcmp(&legacy,&expected,sizeof legacy));
    opt.palette=ICE-1;
    // Preserve the full seven-stop stock gradient on opening, direction-only
    // edits and cancellation. Actual color edits retain all stop positions.
    unsigned cases=0;
    for(int paint=SIGNAL;paint<INK;paint++)if(paint!=CUSTOM){
        for(int reverse=0;reverse<2;reverse++){
            gradientClear(WAVEFORM);
            work.paint[WAVEFORM]=(Paint){paint,reverse};activePaint=WAVEFORM;
            Paint prior=work.paint[WAVEFORM];uint32_t actual[512];
            for(int i=0;i<512;i++)actual[i]=color(i/511.);
            pickerBegin(WAVEFORM,0);
            int exact=gradientDraft.value.count==(paint==MONO?2:7);
            for(int i=0;i<512;i++)exact&=pickerRampColor(i/511.)==actual[i];
            pickerClose(1);
            exact&=!memcmp(&prior,&work.paint[WAVEFORM],sizeof prior);
            expect("Color: stock full-ramp import and unedited Apply exact",exact);
            cases++;
        }
    }
    for(int reverse=0;reverse<2;reverse++){
        gradientClear(WAVEFORM);
        work.paint[WAVEFORM]=(Paint){FROST,reverse};activePaint=WAVEFORM;
        Paint prior=work.paint[WAVEFORM];
        CsgBank priorBank=gradientBank;uint32_t original[512],preview[512],neighbor[16];
        for(int i=0;i<512;i++)original[i]=color(i/511.);
        activePaint=STEREO;
        for(int i=0;i<16;i++)neighbor[i]=color(i/15.);
        activePaint=WAVEFORM;pickerBegin(WAVEFORM,0);
        pickerSetColor(rgb8(250,20,60));
        pickerAdd(233);pickerSetColor(rgb8(15,230,140));
        int exact=gradientDraft.value.count==8;
        for(int i=0;i<512;i++){preview[i]=pickerRampColor(i/511.);exact&=preview[i]==color(i/511.);}
        exact&=!memcmp(&prior,&work.paint[WAVEFORM],sizeof prior)&&!memcmp(&priorBank,&gradientBank,sizeof priorBank);
        activePaint=STEREO;for(int i=0;i<16;i++)exact&=neighbor[i]==color(i/15.);
        activePaint=WAVEFORM;
        expect("Color: live draft preview exact and affects only target without changing committed records",exact);
        pickerClose(0);
        exact=!memcmp(&prior,&work.paint[WAVEFORM],sizeof prior)&&!memcmp(&priorBank,&gradientBank,sizeof priorBank);
        for(int i=0;i<512;i++)exact&=original[i]==color(i/511.);
        expect("Color: Cancel restores exact old ramp, selection and bank",exact);
        pickerBegin(WAVEFORM,0);pickerSetColor(rgb8(250,20,60));pickerAdd(233);pickerSetColor(rgb8(15,230,140));
        pickerClose(1);
        const CsgEntry *e=gradientStored(WAVEFORM);
        exact=work.paint[WAVEFORM].palette==CUSTOM&&work.paint[WAVEFORM].reverse==reverse&&e&&e->has_stops&&e->gradient.count==8;
        for(int i=0;i<512;i++)exact&=preview[i]==color(i/511.)&&preview[i]==gradientSwatch(WAVEFORM,work.paint[WAVEFORM],i/511.);
        expect("Color: arbitrary stop Apply matches full live and selected swatch LUT",exact);
    }
    // Numeric, pointer, add/delete and direction operations on the new native
    // picker handlers. Hidden fixture only; no physical pointer injection.
    work.paint[WAVEFORM]=(Paint){FROST,0};gradientClear(WAVEFORM);
    pickerBegin(WAVEFORM,1);pickerAdd(235);
    int countBefore=gradientDraft.value.count;unsigned ix=picker.index;
    pickerClick(215,130);strcpy(picker.percent,"23.6");
    int input=pickerApplyInput()&&gradientDraft.value.stop[ix].pos==236;
    pickerClick(215,130);strcpy(picker.percent,"33.3");
    input&=!pickerApplyInput()&&gradientDraft.value.stop[ix].pos==236; // duplicate
    picker.typing=0;pickerUpdatePosition();
    pickerFlip();
    int dragX=18+(int)round(449*.75);
    int startX=pickerX(ix),startPos=pickerPosition(ix);
    pickerClick(startX,94);pickerMove(dragX,94);pickerRelease();
    int wanted=1000-(startPos+(int)round((dragX-startX)*1000./449));
    printf("Reverse drag pixel %d yields canonical %d, expected %d\n",dragX,gradientDraft.value.stop[ix].pos,wanted);
    input&=gradientDraft.value.stop[ix].pos==wanted;
    pickerKey(VK_DELETE);
    input&=gradientDraft.value.count==countBefore-1;
    pickerSelect(0);pickerKey(VK_DELETE);
    input&=gradientDraft.value.count==countBefore-1;
    while(gradientDraft.value.count<16)pickerAddGap();
    pickerAddGap();
    input&=gradientDraft.value.count==16&&csg_valid(&gradientDraft.value);
    expect("Color: stop numeric rejects duplicate, reverse-drag maps correctly, endpoint and sixteen-stop bounds",input);
    pickerClose(0);

    // Shared custom global orientation XOR local directions; local override stays
    // independent, and every optional exact stop remains in the global entry.
    work.paint[WAVEFORM]=(Paint){FROST,1};Paint exclusive=work.paint[WAVEFORM];
    work.paint[STEREO]=(Paint){SHARED,0};
    activePaint=WAVEFORM;uint32_t local=color(.27);
    activePaint=MODE_COUNT;pickerBegin(CSG_GLOBAL,0);
    pickerSetColor(rgb8(100,30,20));pickerAdd(318);pickerSetColor(rgb8(30,220,90));
    pickerSelect(gradientDraft.value.count-1);pickerSetColor(rgb8(170,40,255));pickerFlip();
    COLORREF global[512];int exact=1;
    for(int i=0;i<512;i++)global[i]=pickerRampColor(i/511.);
    activePaint=STEREO;for(int i=0;i<512;i++)exact&=global[i]==color(i/511.);
    activePaint=WAVEFORM;exact&=local==color(.27);
    activePaint=MODE_COUNT;pickerClose(1);
    exact&=opt.palette==CUSTOM-1&&!memcmp(&exclusive,&work.paint[WAVEFORM],sizeof exclusive);
    for(int i=0;i<512;i++)exact&=global[i]==color(i/511.);
    expect("Color: global custom draft and Apply exact for Shared only",exact);
    applyMeterMenu(WAVEFORM,10+SHARED);activePaint=WAVEFORM;
    const CsgEntry *g=gradientStored(CSG_GLOBAL);
    expect("Color: shared Custom authored reverse XOR local reverse",
           g&&g->has_stops&&g->global_reverse&&work.paint[WAVEFORM].palette==SHARED&&
           work.paint[WAVEFORM].reverse&&color(0)==global[511]&&color(1)==global[0]);
    // Direction-only edit on Shared keeps its ID, global entry and local XOR.
    CsgEntry globalCopy=*g;
    pickerBegin(WAVEFORM,0);pickerFlip();pickerClose(1);
    expect("Color: Shared direction-only keeps global Custom authored data",
           work.paint[WAVEFORM].palette==SHARED&&!work.paint[WAVEFORM].reverse&&
           !memcmp(&globalCopy,gradientStored(CSG_GLOBAL),sizeof globalCopy)&&color(0)==global[0]);
    paletteLabel(WAVEFORM,labelText,sizeof labelText);
    pickerBegin(CSG_GLOBAL,0);
    int reverseLabel=strstr(labelText,"/ Rev")!=NULL&&pickerPosition(picker.index)==0&&
        picker.index==gradientDraft.value.count-1;
    pickerClose(0);
    expect("Color: displayed shared direction label and global Low entry respect XOR/reverse",reverseLabel);
    gradientClearAll();
    DeleteDC(dc);DeleteObject(sample);dc=oldDC;DestroyWindow(panel);panel=originalPanel;
    opt=defaults;style=automatic;work=INITIAL_WORKSPACE;display=FIXED_DISPLAY;activePaint=MODE_COUNT;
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
    layout = (Arrangement){.shape = shape};
    commitOrder();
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
            RECT area = nativePlotRect(0,w);
            int x = area.left+(area.right-area.left)*3/4;
            for (int y = 0; y < panes[0].bottom; y++)
                bars[on] += (plot.data[(size_t)y * w + x] & 0xffffff) == pixelValue(WHITE);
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
// Real native window geometry, invisible throughout. UI scale may increase
// the effective minimum without altering the user's stored free size.
static void snapScaleGeometry(void) {
    opt=defaults;opt.zoom=100;opt.width=265;opt.height=104;
    style=automatic;locked=0;panelHeight=900;panelScale=1;tab=PLACEMENT;scrollY=0;
    dock=(Dock){.depth=180};dpi=GetDpiForSystem()/96.;fonts();
    WNDCLASSW wc={.lpfnWndProc=proc,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"CompactHiddenSnap"};
    if(!RegisterClassW(&wc)) { expect("Placement: hidden native class",0);return; }
    window=CreateWindowW(wc.lpszClassName,L"",WS_OVERLAPPEDWINDOW,0,0,
                         round(265*dpi),round(104*dpi),NULL,NULL,wc.hInstance,NULL);
    panel=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,652,900,NULL,NULL,NULL,NULL);
    expect("Placement: hidden native window and panel",window&&panel&&!IsWindowVisible(window)&&!IsWindowVisible(panel));
    if(window&&panel) {
        Screens s=screens();
        if(s.count) {
            RECT a=s.info[s.current].rcWork;
            RECT initial={a.left+24,a.top+24,a.left+24+round(265*dpi),a.top+24+round(104*dpi)};
            for(int anchor=1;anchor<=8;anchor++) {
                for(int growSnapped=0;growSnapped<2;growSnapped++) {
                    releaseDock();opt.zoom=100;opt.width=265;opt.height=104;fonts();
                    SetWindowPos(window,NULL,initial.left,initial.top,initial.right-initial.left,initial.bottom-initial.top,
                                 SWP_NOACTIVATE|SWP_NOZORDER);
                    measureSheet();
                    int zoomRow=findSetting(&opt.zoom,VALUE);
                    if(zoomRow<0){expect("Placement: scale setting present",0);break;}
                    if(growSnapped)snapTo(anchor,-1);
                    setValue(rowAt(zoomRow),140);
                    if(!growSnapped)snapTo(anchor,-1);
                    RECT actual;GetWindowRect(window,&actual);
                    RECT desired=snappedBounds(a,anchor,max(px(265),round(opt.width*dpi)),
                                               max(px(104),round(opt.height*dpi)),
                                               round(max(minStrip(anchor),dock.depth)*dpi));
                    int exact=EqualRect(&actual,&desired)&&dock.anchor==anchor&&opt.width==265&&opt.height==104;
                    printf("Scaled snap %d, changed %s: %ld,%ld-%ld,%ld expected %ld,%ld-%ld,%ld\n",
                           anchor,growSnapped?"while snapped":"while Free",
                           actual.left,actual.top,actual.right,actual.bottom,
                           desired.left,desired.top,desired.right,desired.bottom);
                    expect("Placement: scaled snap uses minimum size before anchoring",exact);
                    snapTo(FREE,-1);GetWindowRect(window,&actual);
                    expect("Placement: Free restores usable bounds without overwriting stored compact size",
                           actual.right-actual.left>=min(a.right-a.left,px(265))&&
                           actual.bottom-actual.top>=min(a.bottom-a.top,px(104))&&
                           actual.left>=a.left&&actual.right<=a.right&&actual.top>=a.top&&actual.bottom<=a.bottom&&
                           !dock.anchor&&opt.width==265&&opt.height==104);
                    measureSheet();setValue(rowAt(findSetting(&opt.zoom,VALUE)),100);
                    GetWindowRect(window,&actual);
                    expect("Placement: reducing scale restores requested compact dimensions",
                           EqualRect(&actual,&initial)&&opt.width==265&&opt.height==104);
                }
            }
        } else expect("Placement: local work area available",0);
    }
    if(panel)DestroyWindow(panel);
    if(window){
        // Avoid the production shutdown path (tray/profile) for a test HWND.
        SetWindowLongPtrW(window,GWLP_WNDPROC,(LONG_PTR)DefWindowProcW);
        DestroyWindow(window);
    }
    panel=window=NULL;opt=defaults;dock=(Dock){.depth=180};dpi=1;fonts();
}
// No media files or output audio. Verify display metadata and the actual
// top-down paint path on a tiny asymmetric RGB32 fixture.
static void videoApertureChecks(void) {
    HRESULT ci=CoInitializeEx(NULL,COINIT_MULTITHREADED);
    if(FAILED(ci)) {expect("Media: initialize isolated metadata test",0);return;}
    if(FAILED(MFStartup(MF_VERSION,MFSTARTUP_LITE))) {
        expect("Media: initialize isolated metadata test",0);CoUninitialize();return;
    }
    IMFMediaType *t=NULL;
    if(FAILED(MFCreateMediaType(&t))) {
        expect("Media: create a synthetic media type",0);MFShutdown();CoUninitialize();return;
    }
    RECT whole={0,0,640,368},active={0,0,640,360},r;
    r=videoAperture(t,640,368);expect("Media: no aperture retains full RGB32 buffer",EqualRect(&r,&whole));
    MFVideoArea a={.Area={640,360}};
    IMFMediaType_SetBlob(t,&MF_MT_GEOMETRIC_APERTURE,(UINT8*)&a,sizeof a);
    r=videoAperture(t,640,368);expect("Media: geometric aperture excludes padded rows",EqualRect(&r,&active));
    a.Area.cx=641;IMFMediaType_SetBlob(t,&MF_MT_MINIMUM_DISPLAY_APERTURE,(UINT8*)&a,sizeof a);
    r=videoAperture(t,640,368);expect("Media: invalid aperture falls back safely",EqualRect(&r,&active));
    a.Area.cx=632;a.Area.cy=350;a.OffsetX.value=4;a.OffsetY.value=3;
    IMFMediaType_SetBlob(t,&MF_MT_MINIMUM_DISPLAY_APERTURE,(UINT8*)&a,sizeof a);
    RECT offset={4,3,636,353};r=videoAperture(t,640,368);expect("Media: valid nonzero aperture offsets",EqualRect(&r,&offset));
    a.OffsetX.fract=1;IMFMediaType_SetBlob(t,&MF_MT_MINIMUM_DISPLAY_APERTURE,(UINT8*)&a,sizeof a);
    r=videoAperture(t,640,368);expect("Media: fractional offsets use integral fallback",EqualRect(&r,&active));
    IMFMediaType_Release(t);
    opt=defaults;opt.clear=0;locked=0;
    setBackgroundValues((E2Background){50,100},0);
    // The renderer only uses the reader pointer to distinguish video from stills.
    media=(Media){.w=8,.h=8,.reader=(IMFSourceReader*)1,.aperture={2,1,6,5}};
    media.pixels=calloc(64,4);
    BITMAPINFO bi={0};bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),4,-4,1,32,BI_RGB};
    HDC target=CreateCompatibleDC(NULL);uint32_t *bits=NULL;
    HBITMAP dib=CreateDIBSection(target,&bi,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    int exact=media.pixels&&target&&dib&&bits;
    if(exact){
        for(int y=0;y<8;y++)for(int x=0;x<8;x++)
            ((uint32_t*)media.pixels)[y*8+x]=(x*30<<16)|(y*30<<8)|200;
        SelectObject(target,dib);memset(bits,0,16*4);
        paintMedia(target,0,0,4,4);GdiFlush();
        for(int y=0;y<4;y++)for(int x=0;x<4;x++){
            uint32_t got=bits[y*4+x],raw=((uint32_t*)media.pixels)[(y+1)*8+x+2];
            for(int c=0;c<3;c++)
                exact &= abs((int)((got>>(8*c))&255)-(int)((((raw>>(8*c))&255)+1)/2))<=1;
        }
    }
    expect("Media: actual painter uses correct top-down x/y aperture pixels",exact);
    if(target)DeleteDC(target);if(dib)DeleteObject(dib);
    media.reader=NULL;disposeMedia(&media);
    MFShutdown();CoUninitialize();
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
    longHistory();
    settingsContinuity();
    paletteSamples();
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
    snapScaleGeometry();
    videoApertureChecks();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
