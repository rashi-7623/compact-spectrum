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
static uint64_t traceEnd;
static double scale = 1;
static int px(int v) { return (int)round(v * scale); }
static AudioHistory audioHistory;
#define WHITE (opt.light ? rgb8(26, 32, 44) : rgb8(239, 241, 246))
#define DIM (opt.light ? rgb8(81, 91, 110) : rgb8(155, 161, 176))
static uint32_t paletteSample(double t) {
    if (opt.palette == 6) return hsv(360 * t, 1, 1);
    if (opt.palette == 4) return vivid(t, opt.start, style.mid, opt.end, style.useMid);
    if (opt.palette == 5) return ember(t);
    if (opt.palette) {
        uint32_t a = opt.start, b = opt.end;
        if (opt.palette == 1) {
            a = rgb8(0, 187, 232);
            b = rgb8(139, 86, 245);
        }
        if (opt.palette == 2) {
            a = rgb8(255, 171, 25);
            b = rgb8(243, 44, 92);
        }
        if (opt.palette == 3) return WHITE;
        return vivid(t, a, 0, b, 0);
    }
    // Signal: quiet green to hot red through cool blue and violet.
    static const int stops[][3] = {{29, 231, 107}, {34, 229, 183}, {27, 178, 255}, {77, 94, 255},
                                   {167, 70, 255}, {255, 56, 152}, {255, 46, 39}};
    double p = fmin(5.999, fmax(0, t * 6));
    int k = (int)p;
    double f = p - k;
    int c[3];
    for (int i = 0; i < 3; i++)
        c[i] = stops[k][i] * (1 - f) + stops[k + 1][i] * f;
    return rgb8(c[0], c[1], c[2]);
}
// Cache the palette so even dense displays use one lookup per pixel.
static uint32_t color(double t) {
    static uint32_t lut[512];
    static int current = -1, light, enabled;
    static unsigned int a, b, m;
    if (current != opt.palette || a != opt.start || b != opt.end || m != style.mid ||
        enabled != style.useMid || light != opt.light) {
        current = opt.palette;
        light = opt.light;
        a = opt.start;
        b = opt.end;
        m = style.mid;
        enabled = style.useMid;
        for (int i = 0; i < 512; i++)
            lut[i] = paletteSample(i / 511.);
    }
    return lut[(int)(unit(t) * 511 + .5)];
}
static uint32_t spectrumColor(double db) { return color((db + display.colorTrim + 84.) / 60.); }
static uint32_t levelColor(double magnitude) {
    double db = 20 * log10(fmax(1e-6, magnitude));
    return color((db + display.colorTrim + 54.) / 42.);
}
static void mapPalette(int id) {
    // Positional mapping is an explicit exception for the rainbow palette.
    opt.palette = id;
    style.map = style.waveColor = id == 6;
    style.heatMap = 1;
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
#include "views.h"
#include "spectrum.h"
