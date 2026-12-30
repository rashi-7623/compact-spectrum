#pragma once
// Platform-independent display math. Colors store red in the low byte.
#include <math.h>
#include <stdint.h>
typedef struct {
    int spectrum, map, waveMs, waveChannels, waveGain, waveColor, heatScale, heatSpeed, heatGain, heatMap,
        heatLow, heatHigh, stereoView, stereoZoom, stereoPoint, rmsTime, rmsFloor, rmsPeaks, rmsStyle,
        scopeMs, scopeTrigger, scopeChannel, scopeGain, vuReference, vuTime, vuScale, desktopMargin, iconSafe,
        desktopOpacity, useMid;
    unsigned int mid;
} Visual;
// Keep stored gain units compatible with earlier projects. 1000 now reads as 100%.
static const Visual automatic = {0,     0,   3000, 0,  1000, 0,   0,  16, 8,       0, 20,
                                 20000, 3,   1000, 1,  300,  -72, 1,  1,  18,      1, 0,
                                 1000,  -18, 300,  20, 0,    1,   65, 0,  0x0080ff};
static int visualValid(Visual v) {
#define RANGE(x, a, b) (v.x >= (a) && v.x <= (b))
    return RANGE(spectrum, 0, 2) && RANGE(map, 0, 1) && RANGE(waveMs, 250, 5000) &&
           RANGE(waveChannels, 0, 3) && RANGE(waveGain, 0, 3200) && RANGE(waveColor, 0, 1) &&
           RANGE(heatScale, 0, 2) && RANGE(heatSpeed, 5, 50) && RANGE(heatGain, -24, 36) &&
           RANGE(heatMap, 0, 1) && RANGE(heatLow, 20, 19999) && RANGE(heatHigh, v.heatLow + 1, 20000) &&
           RANGE(stereoView, 0, 3) && RANGE(stereoZoom, 10, 3200) && RANGE(stereoPoint, 1, 5) &&
           RANGE(rmsTime, 10, 2000) && RANGE(rmsFloor, -120, -12) && RANGE(rmsPeaks, 0, 1) &&
           RANGE(rmsStyle, 0, 1) && RANGE(scopeMs, 1, 40) && RANGE(scopeTrigger, 0, 1) &&
           RANGE(scopeChannel, 0, 4) && RANGE(scopeGain, 0, 3200) && RANGE(vuReference, -30, -6) &&
           RANGE(vuTime, 50, 1500) && RANGE(vuScale, 10, 40) && RANGE(desktopMargin, 0, 100) &&
           RANGE(iconSafe, 0, 1) && RANGE(desktopOpacity, 10, 100) && RANGE(useMid, 0, 1);
#undef RANGE
}
static double unit(double f) { return fmin(1, fmax(0, f)); }
static unsigned int packColor(double r, double g, double b) {
    return (unsigned)round(unit(r) * 255) | ((unsigned)round(unit(g) * 255) << 8) |
           ((unsigned)round(unit(b) * 255) << 16);
}
static unsigned int hsv(double h, double s, double v) {
    h = fmod(h + 720, 360) / 60.;
    double p = v * (1 - s), q = v * (1 - s * (h - floor(h))), t = v * (1 - s * (1 - h + floor(h)));
    switch ((int)h) {
    case 0:
        return packColor(v, t, p);
    case 1:
        return packColor(q, v, p);
    case 2:
        return packColor(p, v, t);
    case 3:
        return packColor(p, q, v);
    case 4:
        return packColor(t, p, v);
    default:
        return packColor(v, p, q);
    }
}
static void toHsv(unsigned int rgb, double *h, double *s, double *v) {
    double r = (rgb & 255) / 255., g = ((rgb >> 8) & 255) / 255., b = ((rgb >> 16) & 255) / 255.;
    *v = fmax(r, fmax(g, b));
    double d = *v - fmin(r, fmin(g, b));
    *s = *v ? d / *v : 0;
    *h = d ? fmod(360 + 60 * (*v == r ? (g - b) / d : *v == g ? 2 + (b - r) / d : 4 + (r - g) / d), 360) : 0;
}
static unsigned int vivid(double t, unsigned int a, unsigned int mid, unsigned int b, int useMid) {
    t = unit(t);
    if (useMid) {
        if (t < .5) {
            b = mid;
            t *= 2;
        } else {
            a = mid;
            t = 2 * t - 1;
        }
    }
    double h, s, v, H, S, V;
    toHsv(a, &h, &s, &v);
    toHsv(b, &H, &S, &V);
    if (!s) h = H;
    if (!S) H = h;
    return hsv(h + t * (fmod(H - h + 540, 360) - 180), s + t * (S - s), v + t * (V - v));
}
static unsigned int ember(double t) {
    const unsigned int ramp[] = {0x170b0e, 0x511e32, 0x752887, 0x5639de, 0x3b84ff, 0x94dbff, 0xedfaff};
    double p = unit(t) * 6;
    int i = (int)fmin(p, 5);
    double f = p - i;
    unsigned int c = 0;
    for (int shift = 0; shift < 24; shift += 8)
        c |= (unsigned int)round(((ramp[i] >> shift) & 255) * (1 - f) + ((ramp[i + 1] >> shift) & 255) * f)
             << shift;
    return c;
}
static double frequencyAt(double u, double low, double high, int scale) {
    if (scale == 1) return low + u * (high - low);
    double offset = scale == 2 ? 700 : 0;
    return (low + offset) * pow((high + offset) / (low + offset), u) - offset;
}
// The audio device delivers packets, not one sample per paint. Follow a
// continuous sample position and correct slow device drift without jumping
// to the start of every packet. Never read beyond the latest captured frame.
typedef struct {
    double time, position;
    int rate;
} ScopeClock;
static int scopeLag(ScopeClock *clock, uint64_t end, int rate, double now, int capacity) {
    double elapsed = now - clock->time;
    double target = end - fmin(capacity, rate * .008);
    if (clock->rate != rate || elapsed < 0 || elapsed > 80 || clock->position > end ||
        target - clock->position > rate * .080) {
        clock->position = target;
    } else {
        clock->position += elapsed * rate * .001;
        clock->position += (target - clock->position) * fmin(.1, elapsed / 500.);
    }
    clock->position = fmax(0, fmin(end, fmax((double)end - capacity, clock->position)));
    clock->rate = rate;
    clock->time = now;
    return (int)round(end - clock->position);
}
// Use the newest samples by default. Trigger alignment is opt-in.
static int scopeStart(const double *data, int frames, int count, int channel, int trigger) {
    int start = frames - count;
    if (trigger)
        for (int i = start; i > 0 && i > start - count; i--)
            if (data[2 * i + channel] >= 0 && data[2 * i + channel - 2] < 0) return i;
    return start;
}

// Fixed geometry is the default. Live zoom operates in log gain, independent
// of the level used for coloring. Stored separately from legacy Visual records.
typedef struct {
    int live, minimum, maximum, responseMs, colorTrim, waveLinear, waveFloor;
} Display;
#define FIXED_DISPLAY ((Display){0, 75, 1200, 1200, 0, 1, -60})
static Display display = FIXED_DISPLAY;
static int displayValid(Display d) {
    return (unsigned)d.live <= 1 && d.minimum >= 10 && d.minimum < d.maximum && d.maximum <= 3200 &&
           d.responseMs >= 120 && d.responseMs <= 2000 && d.colorTrim >= -24 && d.colorTrim <= 24 &&
           (unsigned)d.waveLinear <= 1 && d.waveFloor >= -120 && d.waveFloor <= -12;
}
typedef struct {
    double first, second, third, last;
    int active;
} Zoom;
static double viewGain(Zoom *z, double peak, double fixed, double now, int frozen) {
    if (!display.live) {
        *z = (Zoom){0};
        return fixed;
    }
    double low = display.minimum * .01, high = display.maximum * .01;
    double dt = fmin(64., fmax(0., now - z->last));
    if (!z->active) {
        z->first = z->second = z->third = log(fmax(low, fmin(high, fixed)));
        z->active = 1;
        dt = 0;
    }
    z->last = now;
    // Three cascaded stages ease into peak changes without delaying the audio.
    // A step reaches 90% of the requested log gain at k = 5.32.
    if (!frozen && peak > .0001) {
        double target = log(fmax(low, fmin(high, .90 / peak)));
        double k = dt * (target < z->third ? 6.6 : 5.32) / display.responseMs;
        double decay = exp(-k);
        z->third = target +
                   (z->third - target + k * (z->second - target) + .5 * k * k * (z->first - target)) * decay;
        z->second = target + (z->second - target + k * (z->first - target)) * decay;
        z->first = target + (z->first - target) * decay;
    }
    return fmax(low, fmin(high, exp(z->third)));
}
