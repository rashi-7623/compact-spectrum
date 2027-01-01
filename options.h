#pragma once
#include "visual.h"
// Stored mode IDs are part of settings.ini. Append new IDs, never reorder.
typedef enum { SPECTRUM, WAVEFORM, SPECTROGRAM, STEREO, LEVELS, SCOPE, VU, LONG_TRACE, MODE_COUNT } MeterMode;
static const char *modes[MODE_COUNT] = {"Spectrum",   "Waveform",     "Spectrogram", "Stereo scope",
                                        "RMS & Peak", "Oscilloscope", "VU meter",    "Long trace"};
static MeterMode mode;
typedef struct {
    int light, palette, opacity, clear, low, high, floor, ceil, gate, spacing, release;
    int grid, meters, info, labels, zoom, width, height, peak, pinned;
    uint32_t start, end;
} Settings;
static const Settings defaults = {0, 5, 100, 0, 20, 20000, -96, 0, -120, 6,       120,
                                  1, 1, 0,   1, 80, 1747,  797, 1, 1,    1711872, 6373631};
static Settings opt;

static Visual style;
// Keep the original Settings storage layout stable. Store optional features separately.
typedef struct {
    int reserved1, reserved2, smooth, extra[3]; // extra entries are one-based. Zero means no meter.
} Options;
static const Options standard = {0, 0, 0, {0, 0, 0}};
static Options options = {0, 0, 0, {0, 0, 0}};
static const Options studio = {0, 0, 0, {STEREO + 1, SPECTROGRAM + 1, WAVEFORM + 1}};
enum { TILES, ACROSS, DOWN, MAX_PANES = MODE_COUNT };
typedef struct {
    int shape, tail[2];
    // Per-mille positions. Zero means equal spacing.
    int horizontal[5], vertical[5], columns[3], rows[2];
} Arrangement;
static Arrangement layout;
// New fields live outside the original binary profile and preset records.
enum { SHARED, SIGNAL, ICE, FIRE, MONO, CUSTOM, EMBER, RAINBOW, FROST, INK, PAINT_COUNT };
typedef struct {
    int palette, reverse;
    unsigned stops[3];
} Paint;
typedef struct {
    Paint paint[MODE_COUNT];
    int tail[2], horizontal[2], vertical[2], column, row, rail;
    int sensitivity, traceMs, traceGain, traceChannel, traceFill;
} Workspace;
#ifdef COMPACT_NATIVE_BACKGROUND
#define DEFAULT_MONO_SCOPES [STEREO] = {MONO}, [SCOPE] = {MONO},
#else
#define DEFAULT_MONO_SCOPES
#endif
#define INITIAL_WORKSPACE                                                                                    \
    ((Workspace){.paint = {DEFAULT_MONO_SCOPES [WAVEFORM] = {FROST}, [LONG_TRACE] = {MONO}},                   \
                 .sensitivity = 320,                                                                         \
                 .traceMs = 150,                                                                             \
                 .traceGain = 100,                                                                           \
                 .traceChannel = 0,                                                                          \
                 .traceFill = 1})
static Workspace work = INITIAL_WORKSPACE;
// Keep legacy Ink ID readable but never select it in the new UI.
static int effectivePalette(Paint p) {
    int id = p.palette ? p.palette : opt.palette + 1;
    return id == INK ? MONO : id;
}
static int defaultReverse(int meter, Paint p) {
    return meter == WAVEFORM && effectivePalette(p) != FROST;
}
static inline Paint selectPaint(int meter, Paint p, int id, int reset) {
    if (id == INK) id = MONO;
    if (p.palette != id || reset) {
        p.palette = id;
        p.reverse = defaultReverse(meter, p);
    }
    return p;
}
static inline void migrateWorkspaceInk(Workspace *v) {
    for (int i = 0; i < MODE_COUNT; i++)
        if (v->paint[i].palette == INK) v->paint[i].palette = MONO;
}
static int validWorkspace(Workspace v) {
    for (int i = 0; i < MODE_COUNT; i++)
        if ((unsigned)v.paint[i].palette >= PAINT_COUNT || (unsigned)v.paint[i].reverse > 1) return 0;
    for (int i = 0; i < 2; i++)
        if ((unsigned)v.tail[i] > MODE_COUNT || (unsigned)v.horizontal[i] > 1000 ||
            (unsigned)v.vertical[i] > 1000)
            return 0;
    return (unsigned)v.row <= 1000 && (unsigned)v.column <= 1000 && (unsigned)v.rail <= 1000 &&
           v.sensitivity >= 100 && v.sensitivity <= 600 && v.traceMs >= 10 && v.traceMs <= 180 &&
           v.traceGain >= 10 && v.traceGain <= 500 && (unsigned)v.traceChannel <= 3 &&
           (unsigned)v.traceFill <= 1;
}
static int meterList[MAX_PANES], meterCount;
static int *extraSlot(int n) {
    return n < 3 ? &options.extra[n] : n < 5 ? &layout.tail[n - 3] : &work.tail[n - 5];
}
static void legacyEqualize(void) {
    work.rail = work.column = work.row = 0;
    memset(work.horizontal, 0, sizeof work.horizontal);
    memset(work.vertical, 0, sizeof work.vertical);
    memset(layout.horizontal, 0, sizeof layout.horizontal);
    memset(layout.vertical, 0, sizeof layout.vertical);
    memset(layout.columns, 0, sizeof layout.columns);
    memset(layout.rows, 0, sizeof layout.rows);
}
static int validLayout(Arrangement v) {
    if ((unsigned)v.shape > DOWN || (unsigned)v.tail[0] > MODE_COUNT || (unsigned)v.tail[1] > MODE_COUNT)
        return 0;
    for (int i = 0; i < 5; i++)
        if ((unsigned)v.horizontal[i] > 1000 || (unsigned)v.vertical[i] > 1000 ||
            (i < 3 && (unsigned)v.columns[i] > 1000) || (i < 2 && (unsigned)v.rows[i] > 1000))
            return 0;
    return 1;
}
// Upgrade the former fixed side strip once. Keep explicitly tuned settings.
static void legacyWorkspace(void) {
    work = INITIAL_WORKSPACE;
#ifdef COMPACT_NATIVE_BACKGROUND
    // Missing Workspace in an old profile/preset is not evidence of consent
    // to replace its inherited shared palette with the new local default.
    work.paint[STEREO]=(Paint){SHARED};work.paint[SCOPE]=(Paint){SHARED};
#endif
    if (style.rmsTime == 300 && style.rmsFloor == -72) style.rmsTime = automatic.rmsTime;
}
static void selectMeters(void) {
    meterCount = 1;
    meterList[0] = mode;
    for (int i = 0; i < MAX_PANES - 1; i++) {
        int id = *extraSlot(i) - 1;

        if (id < 0 || id >= MODE_COUNT) continue;
        int j = 0;
        while (j < meterCount && meterList[j] != id)
            j++;
        if (j == meterCount) meterList[meterCount++] = id;
    }
    if (opt.meters && meterCount < MAX_PANES) {
        for (int i = 0; i < meterCount; i++)
            if (meterList[i] == LEVELS) return;
        meterList[meterCount++] = LEVELS;
    }
}
static int showing(int id) {
    for (int i = 0; i < meterCount; i++)
        if (meterList[i] == id) return 1;
    return 0;
}
static void commitOrder(void) {
    opt.meters = showing(LEVELS);
    mode = (MeterMode)meterList[0];
    for (int i = 1; i < MAX_PANES; i++)
        *extraSlot(i - 1) = i < meterCount ? meterList[i] + 1 : 0;
}
#ifndef COMPACT_NATIVE_DOCK
static void equalize(void) { legacyEqualize(); }
static void flipMeter(int id) {
    selectMeters();
    if (showing(id)) {
        if (meterCount == 1) return;
        int j = 0;
        for (int i = 0; i < meterCount; i++)
            if (meterList[i] != id) meterList[j++] = meterList[i];
        meterCount = j;
    } else if (meterCount < MAX_PANES)
        meterList[meterCount++] = id;
    equalize();
    commitOrder();
}
#else
static void equalize(void);
static void flipMeter(int id);
#endif
static int validOptions(Options v) {
    for (int i = 0; i < 3; i++)
        if ((unsigned)v.extra[i] > MODE_COUNT) return 0;
    return v.smooth >= 0 && v.smooth <= 300;
}
static int validSettings(Settings v) {
    return v.zoom >= 80 && v.zoom <= 140 && v.low >= 20 && v.high <= 20000 && v.low < v.high &&
           v.floor >= -120 && v.ceil <= 12 && v.ceil > v.floor && v.spacing >= 3 && v.spacing <= 24 &&
           v.opacity >= 20 && v.opacity <= 100 && v.width > 0 && v.width < 50000 && v.height > 0 &&
           v.height < 50000 && v.palette >= 0 && v.palette <= 6 && v.release >= 10 && v.release <= 160;
}

static void resetVisual(Visual *s, int meter) {
#define RESTORE(field) s->field = automatic.field
    Workspace initial = INITIAL_WORKSPACE;
    work.paint[meter] = initial.paint[meter];
    switch (meter) {
    case LONG_TRACE:
        work.traceMs = initial.traceMs;
        work.traceGain = initial.traceGain;
        work.traceChannel = initial.traceChannel;
        work.traceFill = initial.traceFill;
        break;
    case SPECTRUM:
        RESTORE(spectrum);
        RESTORE(map);
        break;
    case WAVEFORM:
        RESTORE(waveMs);
        RESTORE(waveChannels);
        RESTORE(waveGain);
        RESTORE(waveColor);
        break;
    case SPECTROGRAM:
        RESTORE(heatScale);
        RESTORE(heatSpeed);
        RESTORE(heatGain);
        RESTORE(heatMap);
        RESTORE(heatLow);
        RESTORE(heatHigh);
        break;
    case STEREO:
        RESTORE(stereoView);
        RESTORE(stereoZoom);
        RESTORE(stereoPoint);
        break;
    case LEVELS:
        work.sensitivity = initial.sensitivity;
        RESTORE(rmsTime);
        RESTORE(rmsFloor);
        RESTORE(rmsPeaks);
        RESTORE(rmsStyle);
        break;
    case SCOPE:
        RESTORE(scopeMs);
        RESTORE(scopeTrigger);
        RESTORE(scopeGain);
        RESTORE(scopeChannel);
        break;
    case VU:
        RESTORE(vuReference);
        RESTORE(vuTime);
        RESTORE(vuScale);
        break;
    }
#undef RESTORE
}
