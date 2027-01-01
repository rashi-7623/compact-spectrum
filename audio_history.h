#pragma once
// Portable stereo analysis. All times are measured in 5 ms blocks, including
// fractional sample rates such as 44.1 kHz (alternating 220/221 frames).
#include <math.h>
#include <stdint.h>
#include <string.h>
enum { BLOCKS_PER_SECOND = 200, HISTORY = 1024, LEVEL_BLOCKS = 60 };
typedef struct {
    double low[2], high[2], sq[2], avg[2], cross, hz, difference;
    unsigned samples;
    // Transient color-only features; never part of a stored profile.
    float colorBass, colorDepth;
} Block;
typedef struct {
    Block blocks[HISTORY], partial;
    unsigned head, phase, rate;
    double previous[2];
    uint64_t silenceClock, total, colored;
} AudioHistory;
typedef struct {
    double rms[2], peak[2], avg[2], correlation;
} Levels;

static void historyReset(AudioHistory *h, unsigned rate) {
    memset(h, 0, sizeof *h);
    h->rate = rate;
}
static void historyPush(AudioHistory *h, Block block) {
    h->blocks[h->head] = block;
    h->total++;
    h->head = (h->head + 1) % HISTORY;
}
static void historySample(AudioHistory *h, const double *v) {
    Block *a = &h->partial;
    for (int c = 0; c < 2; c++) {
        double s = v[c];
        if (s < a->low[c]) a->low[c] = s;
        if (s > a->high[c]) a->high[c] = s;
        a->sq[c] += s * s;
        double delta = s - h->previous[c];
        a->difference += delta * delta;
        h->previous[c] = s;
        a->avg[c] += fabs(s);
    }
    a->cross += v[0] * v[1];
    a->samples++;
    h->phase += BLOCKS_PER_SECOND;
    if (h->phase >= h->rate) {
        historyPush(h, *a);
        *a = (Block){0};
        h->phase -= h->rate;
    }
}
// WASAPI may stop sending packets on silence. Preserve leftover milliseconds.
static void historySilence(AudioHistory *h, uint64_t now) {
    if (!h->rate || now <= h->silenceClock) return;
    uint64_t count = (now - h->silenceClock) / 5;
    if (!count) return;
    h->silenceClock += count * 5;
    if (count > HISTORY) count = HISTORY;
    for (unsigned i = 0; i < count; i++) {
        h->partial.samples = h->rate / BLOCKS_PER_SECOND;
        historyPush(h, h->partial);
        h->partial = (Block){0};
    }
    h->phase = 0;
}
static Levels historyWindow(const AudioHistory *h, int ms) {
    Levels result = {0};
    double cross = 0;
    unsigned samples = 0;
    for (int j = 0; j < (ms + 2) / 5; j++) {
        const Block *a = &h->blocks[(h->head + HISTORY - 1 - j) % HISTORY];
        cross += a->cross;
        samples += a->samples;
        for (int c = 0; c < 2; c++) {
            result.rms[c] += a->sq[c];
            result.avg[c] += a->avg[c];
            result.peak[c] = fmax(result.peak[c], fmax(-a->low[c], a->high[c]));
        }
    }
    if (!samples) return result;
    result.correlation = cross / sqrt(fmax(1e-30, result.rms[0] * result.rms[1]));
    for (int c = 0; c < 2; c++) {
        result.rms[c] = sqrt(result.rms[c] / samples);
        result.avg[c] /= samples;
    }
    return result;
}

static Levels historyLevels(const AudioHistory *h) { return historyWindow(h, 300); }
