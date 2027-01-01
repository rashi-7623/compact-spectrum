#pragma once
// Waveform-only color emphasis from the already-computed stereo mean-power
// FFT. This does not alter captured samples, Peak Hz, Tone, or meter scale.
#ifdef COMPACT_NATIVE_WAVE_BASS
static int waveFeatureEnabled = 1;
#else
static int waveFeatureEnabled;
#endif
typedef struct {
    double strength, depth, ratio, peak, referenceDb;
    unsigned referenceValid, inactiveBlocks, active;
    uint64_t marked;
    unsigned rate;
} WaveBass;
static WaveBass bassState;
static void resetBass(void) { bassState = (WaveBass){0}; }
static inline void suspendBass(const AudioHistory *h) {
    resetBass();
    bassState.marked = h->total;
    bassState.rate = h->rate;
}
static int waveBassApplicable(void) {
    return waveFeatureEnabled && effectivePalette(work.paint[WAVEFORM]) == RAINBOW &&
           (dynamics.waveInk == BY_FREQUENCY || dynamics.waveInk == BY_BRIGHTNESS);
}
static inline void stampBass(AudioHistory *h, const double *db, size_t n, unsigned hz) {
    if (!hz || !h->rate || !n) return;
    if (bassState.rate != hz || h->total < bassState.marked || !h->total) resetBass();
    bassState.rate = hz;
    uint64_t count = h->total - bassState.marked;
    if (!count) return;
    unsigned a = (unsigned)ceil(25. * 2 * n / hz), b = (unsigned)ceil(120. * 2 * n / hz);
    unsigned z = (unsigned)ceil(5800. * 2 * n / hz);
    a = max(1, a);
    b = min(b, (unsigned)n);
    z = min(z, (unsigned)n);
    double low = 0, whole = 0, peak = -120;
    // With a certified silent ring, no new FFT is necessary to release color.
    if (db) for (unsigned i = a; i < z; i++) {
        double power = fmax(0., exp2(db[i] * .3321928094887362) - 1e-12);
        whole += power;
        if (i < b) {
            low += power;
            peak = fmax(peak, db[i]);
        }
    }
    double ratio = whole > 1e-15 ? low / whole : 0.;
    bassState.ratio = ratio;
    bassState.peak = peak;
    if (peak < -82 || whole < 1e-9) bassState.active = 0;
    else if (ratio >= .48) bassState.active = 1;
    else if (ratio < .30) bassState.active = 0;

    double target = bassState.active ? unit((ratio - .30) / .32) : 0.;
    double dtarget = 0.;
    if (bassState.active) {
        if (!bassState.referenceValid || bassState.inactiveBlocks >= 200) {
            bassState.referenceDb = peak;
            bassState.referenceValid = 1;
        }
        bassState.inactiveBlocks = 0;
        dtarget = unit(.27 + (peak - bassState.referenceDb) / 12.);
        bassState.referenceDb += (peak - bassState.referenceDb) * (1 - exp(-5. * count / 400.));
    } else {
        bassState.inactiveBlocks = (unsigned)min(10000, bassState.inactiveBlocks + count);
    }
    unsigned d = (unsigned)round(4096. * BLOCKS_PER_SECOND / h->rate);
    if (count > HISTORY) count = HISTORY;
    const double alphaUp = 1 - exp(-5. / 25.), alphaDown = 1 - exp(-5. / 45.);
    for (uint64_t k = count; k > 0; k--) {
        unsigned j = (unsigned)(k - 1);
        double alpha = target > bassState.strength ? alphaUp : alphaDown;
        bassState.strength += (target - bassState.strength) * alpha;
        bassState.depth += (dtarget - bassState.depth) * alpha;
        Block *q = &h->blocks[(h->head + HISTORY - 1 - j) % HISTORY];
        q->colorBass = (float)pow(unit((bassState.strength - .16) / .60), .85);
        q->colorDepth = (float)bassState.depth;
        // Refine the centered Hann sample times without overwriting raw Hz.
        if (j + d < HISTORY && j + d < h->total) {
            Block *prior = &h->blocks[(h->head + HISTORY - 1 - j - d) % HISTORY];
            prior->colorBass = q->colorBass;
            prior->colorDepth = q->colorDepth;
        }
    }
    bassState.marked = h->total;
}
static uint32_t candidateWaveInk(double hz, double level, double position, double bass, double depth) {
    if (activePaint != WAVEFORM || paletteId() != RAINBOW || !waveBassApplicable())
        return waveInk(hz, level, position);
    double pitch = unit(log(fmax(20., hz) / 20.) / log(1000.));
    double cold = .45 + .18 * pitch;
    double w = unit(bass);
    double hueMix = unit((depth - .23) / .17);
    uint32_t warm = mixStops(color(0), color(1), hueMix);
    uint32_t ink = mixStops(color(cold), warm, w);
    if (w > .78) {
        double shade = 1. - .62 * unit((depth - .37) / .10) * unit((w - .78) / .22);
        ink = tint(ink, (unsigned)round(shade * 256));
    }
    return ink;
}
