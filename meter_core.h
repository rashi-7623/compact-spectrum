#pragma once
// Single-instance meter engine. No OS headers. Feed stereo samples to audioHistory,
// the current trace and FFT to the meters and provide a pixel surface per frame.
#include "audio_history.h"
#include "options.h"
#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif
#include "plot.h"
static int animationMode = 1;
static int locked, expanded, paused, resetGraph, rate, traceFrames, hold = 1;
static double *trace, frameTime;
// Optional longer sample snapshot; other backends retain the short trace.
static double *longTrace;
static int longTraceFrames, longTraceRate;
static int traceSpan(int capacity, int hz, int ms) {
    return (int)min((int64_t)capacity, max(2, (int64_t)hz * ms / 1000));
}
static uint64_t traceEnd; // End of the displayed sample timeline, not an independently advancing capture clock.
static double scale = 1;
static int px(int v) { return (int)round(v * scale); }
static AudioHistory audioHistory;
#define WHITE (opt.light ? rgb8(26, 32, 44) : rgb8(239, 241, 246))
#define DIM (opt.light ? rgb8(81, 91, 110) : rgb8(155, 161, 176))
// Stops are authored in sRGB. Convert to COLORREF only while baking each ramp.
static const char *paintNames[] = {"Shared", "Signal", "Ice",     "Fire",  "Mono",
                                   "Custom", "Ember",  "Rainbow", "Frost", "Ink"};
static int activePaint = MODE_COUNT;
static unsigned mixStops(unsigned a, unsigned b, double f) {
    unsigned out = 0;
    for (int s = 0; s < 24; s += 8)
        out |= (unsigned)round(((a >> s) & 255) * (1 - f) + ((b >> s) & 255) * f) << s;
    return out;
}
static unsigned sampleStop(int id, double t, const Paint *paint) {
    static const unsigned ramps[][7] = {
        [SIGNAL] = {0x16df94, 0x5fe897, 0x97ec87, 0xe5f275, 0xffca62, 0xff8858, 0xff365e},
        [ICE] = {0x5345af, 0x536ae8, 0x398ffe, 0x20baff, 0x32dedd, 0x87f6ec, 0xe6ffff},
        [FIRE] = {0x962669, 0xcf295c, 0xf34945, 0xff752d, 0xffac37, 0xffda75, 0xfff5cc},
        [RAINBOW] = {0xff454f, 0xffba57, 0x67ed9e, 0x34e2ff, 0x5482ff, 0xbd65fe, 0xff72bc},
        [FROST] = {0xffffff, 0xf8f3ff, 0xeabaff, 0xc483f5, 0x9564e9, 0x6855db, 0x5140be}};
    if (id == EMBER) return ember(t);
    if (id == MONO) return WHITE;
    if (id == INK) return WHITE; // Legacy ID resolves to Mono.
    if (id == CUSTOM) {
        if (paint->palette == SHARED) return vivid(t, opt.start, style.mid, opt.end, style.useMid);
        return vivid(t, paint->stops[0], paint->stops[1], paint->stops[2], 1);
    }
    int j = min(5, (int)(t * 6));
    return pixelValue(mixStops(ramps[id][j], ramps[id][j + 1], t * 6 - j));
}
#include "gradient_runtime.h"
static int paletteId(void) {
    Paint p = activePaint < MODE_COUNT ? work.paint[activePaint] : (Paint){SHARED};
    return gradientPaletteFor(activePaint, p);
}
static int rampIndex(double t, int reverse) {
    int index = (int)(unit(t) * 511 + .5);
    return reverse ? 511 - index : index;
}
// The same quantized position used by the live color cache.
static uint32_t color(double t) {
    typedef struct {
        int id, light, mid;
        unsigned a, b, m, lut[512], revision;
        Paint paint;
        int reverse;
    } Ramp;
    static Ramp cache[MODE_COUNT + 1];
    static const Paint shared = {0};
    const Paint *p = activePaint == MODE_COUNT ? &shared : &work.paint[activePaint];
    int id = paletteId();
    Ramp *v = cache + activePaint;
    if (v->revision != gradientSerial || v->id != id || v->a != opt.start || v->b != opt.end || v->m != style.mid || v->mid != style.useMid ||
        v->light != opt.light || memcmp(&v->paint, p, sizeof *p)) {
        v->id = id;
        v->light = opt.light;
        v->a = opt.start;
        v->b = opt.end;
        v->m = style.mid;
        v->mid = style.useMid;
        v->paint = *p;
        v->revision = gradientSerial;
        const CsgGradient *g = gradientResolve(activePaint, *p, 1, &v->reverse);
        if (g) csg_bake(g, vivid, v->lut);
        else for (int i = 0; i < 512; i++) v->lut[i] = sampleStop(id, i / 511., p);
    }
    return v->lut[rampIndex(t, v->reverse)];
}
static uint32_t spectrumColor(double db) { return color((db + display.colorTrim + 84.) / 60.); }
static uint32_t levelColor(double magnitude) {
    double db = 20 * log10(fmax(1e-6, magnitude));
    return color((db + display.colorTrim + 54.) / 42.);
}
static void mapPalette(int id) {
    // Positional mapping is an explicit exception for the rainbow palette.
    opt.palette = id;
    if (gradientBank.entry[CSG_GLOBAL].used) gradientBind(CSG_GLOBAL, 0);
    if (work.paint[SPECTRUM].palette == SHARED) style.map = id == RAINBOW - 1;
    style.waveColor = id == RAINBOW - 1;
    if (work.paint[SPECTROGRAM].palette == SHARED) style.heatMap = 1;
}
static void upgradeVisual(void) {
    if (!style.waveGain) style.waveGain = 100;
    if (!style.scopeGain) style.scopeGain = 100;
    if (opt.palette != 6) style.map = style.waveColor = 0;
}
static double bars[1024], peaks[1024], topDb = -120, topHz;
static int prevCount, displayRate;
static int bin(double f, size_t n) { return max(1, min((int)n - 1, (int)round(f * 2 * n / displayRate))); }
#include "dynamics.h"
#include "bass_emphasis.h"
#ifdef COMPACT_NATIVE_BACKGROUND
#include "mono_render.h"
#endif
#include "views.h"
#include "spectrum.h"
