// Stored separately so previous Visual and Display records keep their byte layout.
typedef struct {
    int waveInk, riseMs, decayDb, reactiveBars, peakMs, averageMs;
} Dynamics;
enum { BY_FREQUENCY, BY_LEVEL, BY_TIME, BY_BRIGHTNESS };
#define DEFAULT_DYNAMICS ((Dynamics){BY_FREQUENCY, 0, 156, 0, 10, 800})
static Dynamics dynamics = DEFAULT_DYNAMICS;
static int validDynamics(Dynamics d) {
    return (unsigned)d.waveInk <= BY_BRIGHTNESS && (unsigned)d.riseMs <= 500 && d.decayDb >= 5 &&
           d.decayDb <= 240 && (unsigned)d.reactiveBars <= 1 && d.peakMs >= 5 && d.peakMs <= 500 &&
           d.averageMs >= 100 && d.averageMs <= 3000;
}

// The existing Blood FFT contains mean stereo power, including anti-phase signals.
// Peak frequency is not necessarily the fundamental of a note.
static double dominantHz(const double *db, size_t n, int hz) {
    if (!hz || n < 3) return 0;
    int first = max(1, (int)ceil(20. * 2 * n / hz)), last = min((int)n - 1, (int)floor(20000. * 2 * n / hz));
    if (first > last) return 0;
    int k = first;
    for (int i = first + 1; i <= last; i++)
        if (db[i] > db[k]) k = i;
    if (db[k] <= -112) return 0;
    double offset = 0;
    if (k > first && k < last) {
        double curvature = db[k - 1] - 2 * db[k] + db[k + 1];
        if (curvature < 0) offset = fmin(.5, fmax(-.5, .5 * (db[k - 1] - db[k + 1]) / curvature));
    }
    return (k + offset) * hz / (2. * n);
}
static void stampFrequency(AudioHistory *h, double hz) {
    // Color recent samples immediately. Refine them once the center of the
    // Hann window reaches the sample. Earlier history keeps its own hue.
    if (!h->rate || !h->total) return;
    uint64_t count = h->total - h->colored;
    if (count > HISTORY) count = HISTORY;
    unsigned delay = (unsigned)round(4096. * BLOCKS_PER_SECOND / h->rate);
    for (unsigned j = 0; j < count; j++) {
        Block *b = &h->blocks[(h->head + HISTORY - 1 - j) % HISTORY];
        b->hz = hz;
        if (hz > 0 && j + delay < HISTORY && j + delay < h->total)
            h->blocks[(h->head + HISTORY - 1 - j - delay) % HISTORY].hz = hz;
    }
    h->colored = h->total;
}
// First-difference energy relative to signal energy tracks brightness in 5 ms.
// Unlike the strongest FFT bin this also reacts to hats over sustained bass.
static double brightness(const Block *q, unsigned hz) {
    double energy = q->sq[0] + q->sq[1];
    return energy > 1e-14 ? hz * asin(unit(.5 * sqrt(q->difference / energy))) / 3.141592653589793 : 0;
}
static uint32_t waveInk(double hz, double level, double position) {
    if (dynamics.waveInk == BY_LEVEL) return levelColor(level);
    if (dynamics.waveInk == BY_TIME) return color(position);
    double pitch = unit(log(fmax(20., hz) / 20.) / log(1000.));
    return color(pitch);
}

// Live alters display gain only. Raw readings and the captured samples stay calibrated.
// Geometric mean of 5 ms stereo peaks over a rolling window, equivalent to averaging
// decibels. Ignore silence rather than zooming into noise between phrases.
static double averagePeak(const AudioHistory *h) {
    double sum = 0;
    int active = 0;
    for (unsigned j = 0; j < (unsigned)dynamics.averageMs / 5; j++) {
        const Block *b = h->blocks + (h->head + HISTORY - 1 - j) % HISTORY;
        double p = fmax(fmax(-b->low[0], b->high[0]), fmax(-b->low[1], b->high[1]));
        if (p > .0001) {
            sum += log(p);
            active++;
        }
    }
    return active ? exp(sum / active) : 0;
}
// The UI's 100% reference is 10x in legacy trace units. Decibel displays
// already have their own scale, so this reference should add exactly 0 dB.
static double meterLift(Zoom *zoom, double peak) {
    return 20 * log10(viewGain(zoom, peak, 10., frameTime, paused) / 10.);
}
static double liveDb, livePeak;
static void updateLiveLevel(double peak) {
    static Zoom zoom;
    livePeak = peak;
    liveDb = meterLift(&zoom, peak);
}
// An explicit quick action changes timing, not display sensitivity. A
// listener can compare the same dB scale and see the response difference.
static void fastLevelResponse(void) {
    style.rmsTime = 25;
    dynamics.peakMs = 5;
    dynamics.riseMs = 0;
    dynamics.decayDb = 220;
}
static double followDb(double was, double target, double dt) {
    if (target <= was) return fmax(target, was - dynamics.decayDb * dt * .001);
    double mix = dynamics.riseMs ? -expm1(-dt / dynamics.riseMs) : 1.;
    return was + (target - was) * mix;
}
static uint32_t barInk(double position, double loudness) {
    return color(.28 + .72 * unit(dynamics.reactiveBars ? loudness : position));
}
