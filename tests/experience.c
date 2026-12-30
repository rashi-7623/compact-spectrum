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

int main(void) {
    SetProcessDPIAware();
    QueryPerformanceFrequency(&frequency);
    opt = defaults;
    style = automatic;
    display = FIXED_DISPLAY;
    fixedWave();
    colors();
    help();
    for (int step = 2; step <= 4; step++) {
        compactLayout(800, step * .5);
        compactLayout(265, step * .5);
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
