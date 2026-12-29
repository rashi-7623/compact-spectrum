#pragma once
#include "visual.h"
// Stored mode IDs are part of settings.ini. Append new IDs, never reorder.
typedef enum { SPECTRUM, WAVEFORM, SPECTROGRAM, STEREO, LEVELS, SCOPE, VU, MODE_COUNT } MeterMode;
static const char *modes[MODE_COUNT] = {"Spectrum",   "Waveform",     "Spectrogram", "Stereo scope",
                                        "RMS & Peak", "Oscilloscope", "VU meter"};
static MeterMode mode;
typedef struct {
    int light, palette, opacity, clear, low, high, floor, ceil, gate, spacing, release;
    int grid, meters, info, labels, zoom, width, height, peak, pinned;
    uint32_t start, end;
} Settings;
static const Settings defaults = {0, 0, 100, 0, 20,  20000, -96, 0, -120, 6,        55,
                                  1, 1, 0,   1, 100, 990,   345, 1, 0,    0xcddd0f, 0xff63a9};
static Settings opt;

static Visual style;
// Keep the original Settings storage layout stable. Store optional features separately.
typedef struct {
    int reserved1, reserved2, smooth, extra[3]; // extra entries are one-based. Zero means no meter.
} Options;
static const Options standard = {0, 0, 0, {0, 0, 0}};
static Options options = {0, 0, 0, {0, 0, 0}};
static int meterList[4], meterCount;
// Legacy layouts used one whole grid cell for the level meter.
// Preserve all other plots, choosing the first remaining plot as primary.
static int migrateLevels(void) {
    if (mode != LEVELS && options.extra[0] != LEVELS + 1 && options.extra[1] != LEVELS + 1 &&
        options.extra[2] != LEVELS + 1)
        return 0;
    int next = 0;
    for (int i = 0; i < 3; i++) {
        int id = options.extra[i];
        if (!id) continue;
        if (id == LEVELS + 1) continue;
        if (mode == LEVELS)
            mode = (MeterMode)(id - 1);
        else
            options.extra[next++] = id;
    }
    if (mode == LEVELS) mode = SPECTRUM;
    while (next < 3)
        options.extra[next++] = 0;
    opt.meters = 1;
    return 1;
}
static void selectMeters(void) {
    meterCount = 1;
    meterList[0] = mode;
    for (int i = 0; i < 3; i++) {
        int id = options.extra[i] - 1;
        if (id < 0 || id >= MODE_COUNT) continue;
        int j = 0;
        while (j < meterCount && meterList[j] != id)
            j++;
        if (j == meterCount) meterList[meterCount++] = id;
    }
}
static int showing(int id) {
    for (int i = 0; i < meterCount; i++)
        if (meterList[i] == id) return 1;
    return 0;
}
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
    switch (meter) {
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
