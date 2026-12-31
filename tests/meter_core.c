// Compile on any host with a C11 compiler and the standard math library.
#include "../meter_core.h"
#include "../controls.h"
#include <assert.h>
#include "../motion.h"

static void motionTest(void) {
    Motion m = {0};
    int moving = 0;
    assert(glide(&m, &m, 0, 0, 1, &moving) == 0);
    assert(glide(&m, &m, 1, 10, 1, &moving) == 0 && moving);
    double mid = glide(&m, &m, 1, 60, 1, &moving);
    assert(mid > 0 && mid < 1);
    assert(glide(&m, &m, 0, 60, 1, &moving) == mid);
    moving = 0;
    assert(glide(&m, &m, 0, 350, 1, &moving) == 0 && !moving);
    assert(glide(&m, &m, 1, 370, 0, &moving) == 1 && !moving);
    assert(glide(&m, &moving, 0, 380, 1, &moving) == 0 && !moving);
}
static uint32_t frame[200 * 100];
static double samples[8192 * 2], db[4096];

static void displayTest(void) {
    assert(displayValid(display) && !display.live);
    Display invalid = display;
    invalid.minimum = display.maximum;
    assert(!displayValid(invalid));
    mapPalette(6);
    assert(style.map && style.waveColor);
    mapPalette(0);
    assert(!style.map && !style.waveColor);
    style.scopeGain = style.waveGain = 0;
    style.map = style.waveColor = 1;
    upgradeVisual();
    assert(style.waveGain == 100 && style.scopeGain == 100 && !style.map && !style.waveColor);
    uint32_t quiet = levelColor(.001), loud = levelColor(.5);
    assert(((quiet >> 8) & 255) > 210 && (quiet & 255) < 50);
    assert((loud & 255) > 235 && ((loud >> 8) & 255) < 64);
    assert(levelColor(.025) != levelColor(.08) && spectrumColor(-60) != spectrumColor(-42));
    assert(display.waveLinear);
    display.waveLinear = 0;
    assert(waveHeight(.001) == 0 && waveHeight(1) == 1);
    assert(fabs(waveHeight(.01) - 1. / 3) < 1e-6);
    Zoom z = {0};
    assert(viewGain(&z, .01, 1., 0, 0) == 1. && viewGain(&z, .7, 1., 16, 0) == 1.);
    display.live = 1;
    display.minimum = 90;
    display.maximum = 400;
    assert(viewGain(&z, .02, 1, 0, 0) == 1);
    double first = viewGain(&z, .02, 1, 16, 0);
    assert(first > 1 && first < 1.001);
    double prev = first;
    for (int i = 2; i < 200; i++) {
        double g = viewGain(&z, .02, 1, i * 16, 0);
        assert(g >= prev && g <= 4.);
        prev = g;
    }
    assert(prev > 3.99 && viewGain(&z, 1, 1, 3200, 1) == prev);
    assert(viewGain(&z, 0, 1, 3216, 0) == prev);
    for (int i = 202; i < 325; i++) {
        double g = viewGain(&z, 1., 1, i * 16, 0);
        assert(g <= prev + .001 && g >= .9);
        prev = g;
    }
    assert(prev < .91 && levelColor(.5) == loud);
    display = FIXED_DISPLAY;
    assert(viewGain(&z, .01, 2., 5200, 0) == 2.);
    style = automatic;
}
static void heatTest(void) {
    rate = displayRate = 48000;
    frameTime = 1000;
    for (int i = 0; i < 4096; i++)
        db[i] = -120;
    for (int i = 0; i < 20000; i++)
        frame[i] = 0xf9fafd;
    drawSpectrogram(0, 0, 200, 100, db, 4096);
    for (int i = 0; i < 20000; i++)
        assert(frame[i] == 0xf9fafd);
    for (int i = 0; i < 4096; i++)
        db[i] = -96;
    frameTime += 64;
    drawSpectrogram(0, 0, 200, 100, db, 4096);
    uint32_t pale = frame[199];
    assert((pale & 255) > 210 && pale != 0xf9fafd);
    for (int i = 0; i < 20000; i++)
        frame[i] = 0x0a0a0a;
    paused = 1;
    drawSpectrogram(0, 0, 200, 100, db, 4096);
    assert((frame[199] & 255) < 36);
    paused = 0;
}
static int columnHeight(int x) {
    int count = 0;
    for (int y = 0; y < 100; y++)
        count += frame[y * 200 + x] != 0;
    return count;
}
static void waveformSurge(void) {
    for (int linear = 0; linear <= 1; linear++) {
        historyReset(&audioHistory, 48000);
        display = FIXED_DISPLAY;
        drawWaveform(0, 0, 200, 100, 0);
        display.live = 1;
        display.waveLinear = linear;
        historyPush(&audioHistory, (Block){.high = {.05, .05}});
        for (int i = 0; i < 70; i++) {
            frameTime += 50;
            updateLiveLevel(averagePeak(&audioHistory));
            drawWaveform(0, 0, 200, 100, 0);
        }
        // Two peaks in adjacent columns before Live has time to settle.
        int blocks = style.waveMs / 5 / 200;
        for (int i = 0; i < 2 * blocks; i++) {
            double v = i < blocks ? .4 : 1.;
            historyPush(&audioHistory, (Block){.high = {v, v}});
        }
        frameTime += 16;
        memset(frame, 0, sizeof frame);
        drawWaveform(0, 0, 200, 100, 0);
        int top = columnHeight(199);
        // dB at the 100% reference no longer includes the legacy +20 dB.
        // The default +1.58 dB Live ceiling gives about 53 lit pixels
        // after the soft knee and center rule. Linear keeps its old size.
        printf("Live Waveform %s: strong %d/nearby %d px\n",
               linear ? "Linear" : "dB", top, columnHeight(198));
        fflush(stdout);
        assert(columnHeight(198) < top &&
               (linear ? top > 54 && top <= 98 : top >= 51 && top <= 54));
    }
    display = FIXED_DISPLAY;
    updateLiveLevel(0);
}
static void joinedWaveform(void) {
    // 0.1 at the new reference gain should occupy 27% of the full height on one side.
    assert(style.waveGain == 1000 && display.waveLinear);
    assert(waveExtent(.5) == .5 && waveExtent(1.) == 1.);
    assert(waveExtent(1.) < waveExtent(2.) && waveExtent(2.) < waveExtent(10.) &&
           waveExtent(100.) * .27 < .49);
    // A one-sided input must never light up the other half.
    for (int ch = 0; ch < 2; ch++) {
        historyReset(&audioHistory, 48000);
        for (int i = 0; i < 2400; i++) {
            double pair[2] = {0};
            pair[ch] = (i & 1) ? .1 : -.1;
            historySample(&audioHistory, pair);
        }
        memset(frame, 0, sizeof frame);
        drawWaveform(0, 0, 200, 100, 0);
        int hits[2] = {0};
        for (int i = 0; i < 20000; i++)
            if (frame[i]) {
                assert(i / 200 >= 23 && i / 200 < 77);
                hits[i >= 10000]++;
            }
        assert(hits[ch] > 0 && !hits[1 - ch]);
        assert(frame[(ch ? 74 : 25) * 200 + 199] != 0);
    }
}
static int waveSideHeight(double left, double right, int ch) {
    historyReset(&audioHistory, 48000);
    for (int i = 0; i < 200; i++) historyPush(&audioHistory, (Block){.high = {left, right}});
    memset(frame, 0, sizeof frame);
    drawWaveform(0, 0, 200, 100, 0);
    int lit = 0;
    for (int y = ch ? 51 : 0; y < (ch ? 100 : 50); y++) lit += frame[y * 200 + 20] != 0;
    return lit;
}

static uint32_t scopeFrame[864 * 100];
static int scopeSampleY(int x, int side) {
    int best = -1;
    for (int y = side ? 51 : 0; y < (side ? 100 : 50); y++)
        if (scopeFrame[y * 864 + x]) {
            assert(best < 0); // At a constant, isolated column there is one line.
            best = y;
        }
    return best;
}

static void fixedReferences(void) {
    Display savedDisplay = display;
    Visual savedStyle = style;
    Settings savedOpt = opt;
    Plot savedPlot = plot;
    opt = defaults;
    opt.grid = 0;
    display = FIXED_DISPLAY;
    style = automatic;
    style.waveMs = 1000;
    style.waveChannels = 0;
    activePaint = WAVEFORM;
    plot = (Plot){.data = frame, .stride = 200, .right = 200, .bottom = 100};
    display.waveLinear = 0;
    const int expected[] = {0, 0, 0, 4, 9, 14, 18, 23, 27};
    int good = 1;
    for (int i = 0; i < 9; i++) {
        int db = -80 + i * 10;
        int height = waveSideHeight(pow(10., db / 20.), 0, 0);
        printf("Fixed Waveform 100%% at %+d dBFS: %d px (reference %d)\n", db, height, expected[i]);
        good &= height == expected[i];
    }
    int boosted = 0, right = 0, linear = 0;
    style.waveGain = 2000;
    boosted = waveSideHeight(.001, 0, 0);
    style.waveGain = 1000;
    right = waveSideHeight(0, .1, 1);
    display.waveLinear = 1;
    linear = waveSideHeight(.1, 0, 0);
    printf("Waveform: +6 dB at floor=%d px; right -20 dBFS=%d px excluding center; Linear reference=%d px\n",
           boosted, right, linear);
    good &= boosted == 3 && right == 17 && linear == 27;

    // Live expresses gain as a fraction of that dB reference as well.
    // Hold the exact sample, use a larger legal ceiling so the response
    // spans enough actual pixels to verify the delayed adaptation.
    display.waveLinear = 0;
    display.live = 1;
    display.maximum = 3200;
    livePeak = .02;
    frameTime += 16;
    int waveStart = waveSideHeight(.01, 0, 0);
    int waveLoud = waveStart;
    for (int i = 0; i < 200; i++) {
        frameTime += 16;
        waveLoud = waveSideHeight(.01, 0, 0);
    }
    livePeak = 0;
    frameTime += 16;
    int waveSilent = waveSideHeight(.01, 0, 0);
    livePeak = 1;
    frameTime += 16;
    int waveInitialDrop = waveSideHeight(.01, 0, 0);
    int waveRecovered = waveInitialDrop;
    for (int i = 0; i < 300; i++) {
        frameTime += 16;
        waveRecovered = waveSideHeight(.01, 0, 0);
    }
    printf("Live dB Waveform held sample: start %d, quiet lift %d, silence %d, loud step %d, recovery %d px\n",
           waveStart, waveLoud, waveSilent, waveInitialDrop, waveRecovered);
    good &= waveStart == 9 && waveLoud == 14 && waveSilent == waveLoud &&
            waveInitialDrop == waveLoud && waveRecovered == 0;
    display = FIXED_DISPLAY;
    drawWaveform(0, 0, 200, 100, 0);
    // The same stored gain is still the useful 10x reference in Linear.
    style.scopeChannel = 0;
    style.scopeMs = 18;
    style.scopeTrigger = 1;
    style.scopeGain = 1000;
    activePaint = SCOPE;
    displayRate = rate = 48000;
    trace = samples;
    traceFrames = 8192;
    traceEnd = 8192;
    plot = (Plot){.data = scopeFrame, .stride = 864, .right = 864, .bottom = 100};
    for (int i = 0; i < traceFrames; i++) {
        trace[2 * i] = .1;
        trace[2 * i + 1] = -.05;
    }
    int fixedL[3], fixedR[3], tip = 0;
    for (int j = 0; j < 3; j++) {
        trace[2 * 8100] = j == 1 ? 1. : .1;
        memset(scopeFrame, 0, sizeof scopeFrame);
        drawScope(0, 0, 864, 100, 0, (double[]){trace[2 * 8100], .05});
        fixedL[j] = 50 - scopeSampleY(50, 0);
        fixedR[j] = scopeSampleY(50, 1) - 50;
        if (j == 1)
            for (int y = 0; y < 50; y++)
                if (scopeFrame[y * 864 + 772]) {tip = 50 - y; break;}
    }
    printf("Fixed Scope L %d/%d/%d px, R %d/%d/%d px, exceptional peak %d px\n",
           fixedL[0], fixedL[1], fixedL[2], fixedR[0], fixedR[1], fixedR[2], tip);
    good &= fixedL[0] == 30 && fixedL[1] == 30 && fixedL[2] == 30 &&
            fixedR[0] == 15 && fixedR[1] == 15 && fixedR[2] == 15 && tip > 30 && tip <= 48;

    // Gain is common to both channels below the knee. Live retains its
    // shared peak fit and follows the same response curve, including silence.
    style.scopeGain = 500;
    memset(scopeFrame, 0, sizeof scopeFrame);
    drawScope(0, 0, 864, 100, 0, (double[]){.1, .05});
    int lowL = 50 - scopeSampleY(50, 0), lowR = scopeSampleY(50, 1) - 50;
    good &= lowL == 15 && lowR == 8;
    style.scopeGain = 1000;
    memset(scopeFrame, 0, sizeof scopeFrame);
    drawScope(0, 0, 864, 100, 0, (double[]){.1, .05});
    display.live = 1;
    livePeak = .05;
    frameTime += 16;
    memset(scopeFrame, 0, sizeof scopeFrame);
    drawScope(0, 0, 864, 100, 0, (double[]){.1, .05});
    int liveStart = 50 - scopeSampleY(50, 0);
    for (int i = 0; i < 200; i++) {
        frameTime += 16;
        memset(scopeFrame, 0, sizeof scopeFrame);
        drawScope(0, 0, 864, 100, 0, (double[]){.1, .05});
    }
    int liveEnd = 50 - scopeSampleY(50, 0), liveR = scopeSampleY(50, 1) - 50;
    livePeak = 0;
    frameTime += 16;
    memset(scopeFrame, 0, sizeof scopeFrame);
    drawScope(0, 0, 864, 100, 0, (double[]){.1, .05});
    int silentGain = 50 - scopeSampleY(50, 0);
    trace[2 * 8100] = 1.;
    livePeak = 1.;
    frameTime += 16;
    memset(scopeFrame, 0, sizeof scopeFrame);
    drawScope(0, 0, 864, 100, 0, (double[]){1., .05});
    int fitL = 50 - scopeSampleY(50, 0), fitR = scopeSampleY(50, 1) - 50;
    printf("Scope 50%% %d/%d px, Live start/end L %d/%d, R %d, silence %d, shared fit %d/%d\n",
           lowL, lowR, liveStart, liveEnd, liveR, silentGain, fitL, fitR);
    good &= liveStart == 30 && liveEnd == 36 && liveR == 18 && silentGain == liveEnd &&
            fitL == 5 && abs(fitL - 2 * fitR) <= 1;
    // Restore shared state and reset the Live Zoom instance for later tests.
    display = FIXED_DISPLAY;
    trace[2 * 8100] = .1;
    drawScope(0, 0, 864, 100, 0, (double[]){.1, .05});
    updateLiveLevel(0);
    display = savedDisplay;
    style = savedStyle;
    opt = savedOpt;
    plot = savedPlot;
    activePaint = MODE_COUNT;
    fflush(stdout);
    assert(good);
}
// dB floor must determine visibility independently of the legacy Linear
// low-amplitude cutoff. Compare both selected channels against the scaled
// reference and the joined view against its existing one-pixel center rule.
static void quietFloorReference(void) {
    Display savedDisplay = display;
    Visual savedStyle = style;
    Settings savedOpt = opt;
    Plot savedPlot = plot;
    display = FIXED_DISPLAY;
    display.waveLinear = 0;
    style = automatic;
    opt = defaults;
    opt.grid = 0;
    style.waveMs = 1000;
    activePaint = WAVEFORM;
    plot = (Plot){.data = frame, .stride = 200, .right = 200, .bottom = 100};
    int all = 0, mismatches = 0, monotonic = 1;
    const int floors[] = {-120, -96, -60, -12}, gains[] = {100, 1000, 2000, 3200};
    for (int f = 0; f < 4; f++) {
        display.waveFloor = floors[f];
        for (int g = 0; g < 4; g++) {
            style.waveGain = gains[g];
            int prev[4] = {0};
            for (int db = -130; db <= 0; db += 5) {
                double amplitude = pow(10., db / 20.);
                double normalized = fmax(0., 1. - (db + 20 * log10(gains[g] * .001)) / floors[f]);
                if (normalized > 1.) {
                    double excess = normalized - 1.;
                    normalized = 1. + excess / (1. + excess / (.49 / .27 - 1.));
                }
                double raw = 27 * normalized;
                int expected = (int)round(raw);
                int measured[4];
                style.waveChannels = 1;
                measured[0] = waveSideHeight(amplitude, 0, 0);
                style.waveChannels = 2;
                measured[1] = waveSideHeight(0, amplitude, 0);
                style.waveChannels = 0;
                measured[2] = waveSideHeight(amplitude, 0, 0);
                measured[3] = waveSideHeight(0, amplitude, 1);
                for (int ch = 0; ch < 4; ch++) {
                    int ref = ch == 3 ? max(0, expected - 1) : expected;
                    // Floating-point rounding at an exact half-pixel can
                    // differ by one; don't tolerate general pixel errors.
                    int tie = fabs(raw - floor(raw) - .5) < 1e-9;
                    mismatches += measured[ch] != ref && !(tie && abs(measured[ch] - ref) <= 1);
                    monotonic &= measured[ch] >= prev[ch];
                    prev[ch] = measured[ch];
                    all++;
                }
                if (floors[f] == -120 && gains[g] == 1000 && db >= -125 && db <= -105) {
                    printf("Quiet floor %d dBFS: L/R selected=%d/%d px joined=%d/%d ref=%d\n",
                           db, measured[0], measured[1], measured[2], measured[3], expected);
                }
            }
        }
    }
    printf("Quiet floor matrix: %d values, %d mismatch, monotonic %d\n", all, mismatches, monotonic);
    fflush(stdout);
    assert(!mismatches && monotonic);
    display.waveFloor = -120;
    style.waveGain = 1000;
    style.waveChannels = 1;
    int invalid = waveSideHeight(0, 0, 0) + waveSideHeight(NAN, 0, 0) +
                  waveSideHeight(INFINITY, 0, 0) + waveSideHeight(-1, 0, 0);
    // A distant full-scale beat does not change an already-visible quiet
    // historical sample at the corrected floor.
    const double a = pow(10., -110. / 20.);
    int before = waveSideHeight(a, 0, 0);
    audioHistory.blocks[199].high[0] = 1.;
    memset(frame, 0, sizeof frame);
    drawWaveform(0, 0, 200, 100, 0);
    int after = 0;
    for (int y = 0; y < 50; y++) after += frame[y * 200 + 20] != 0;
    display.waveLinear = 1;
    style.waveChannels = 0;
    int linear = waveSideHeight(.1, 0, 0);
    printf("Quiet floor/gain/channel matrix: %d values, %d mismatch, monotonic %d, invalid %d, history %d/%d, Linear %d\n",
           all, mismatches, monotonic, invalid, before, after, linear);
    fflush(stdout);
    display = savedDisplay;
    style = savedStyle;
    opt = savedOpt;
    plot = savedPlot;
    activePaint = MODE_COUNT;
    assert(!mismatches && monotonic && !invalid && before == 2 && after == before && linear == 27);
}
static void levelResponseAndReadout(void) {
    Display savedDisplay = display;
    Visual savedStyle = style;
    Dynamics savedDynamics = dynamics;
    Settings savedOpt = opt;
    Workspace savedWork = work;
    Plot savedPlot = plot;
    double savedFocus = levelFocus, savedLive = liveDb;
    int savedReset = resetGraph;
    static uint32_t pixels[180 * 160];
    display = FIXED_DISPLAY;
    opt = defaults;
    opt.grid = 0;
    opt.labels = 1;
    style = automatic;
    dynamics = DEFAULT_DYNAMICS;
    work = INITIAL_WORKSPACE;
    for (int i = 0; i < 3; i++) {
        work.sensitivity = (int[]){100, 320, 600}[i];
        int sensitivity = work.sensitivity;
        style.rmsTime = 300;
        dynamics.peakMs = 100;
        dynamics.riseMs = 250;
        dynamics.decayDb = 20;
        fastLevelResponse();
        assert(work.sensitivity == sensitivity && style.rmsTime == 25 &&
               dynamics.peakMs == 5 && dynamics.riseMs == 0 && dynamics.decayDb == 220);
    }
    style = automatic;
    dynamics = DEFAULT_DYNAMICS;
    work.sensitivity = 100;
    work.paint[LEVELS] = (Paint){SIGNAL};
    style.rmsStyle = 1;
    style.rmsPeaks = 1;
    activePaint = LEVELS;
    levelFocus = liveDb = 0;
    const double peak[2] = {.5, .25}, rms[2] = {.25, .125};
    for (int i = 0; i < 4; i++) {
        int w = (int[]){40, 180, 40, 180}[i], h = (int[]){22, 100, 160, 160}[i];
        plot = (Plot){.data = pixels, .stride = 180, .right = w, .bottom = h};
        memset(pixels, 0, sizeof pixels);
        resetGraph = 1;
        frameTime += 16;
        drawLevels(0, 0, w, h, rgb8(29,29,29), peak, rms);
        if (i < 2) assert(plot.captions == 0);
        else if (i == 2) {
            assert(plot.captions == 2 && !strcmp(plot.labels[0].text, "L") &&
                   !strcmp(plot.labels[1].text, "R"));
        } else {
            assert(plot.captions == 2 && !strcmp(plot.labels[0].text, "L -12 dBFS") &&
                   !strcmp(plot.labels[1].text, "R -18 dBFS"));
            // The numeric values are measured RMS, never visual gain or
            // sensitivity. Keep them stable at the same actual signal.
            work.sensitivity = 320;
            display.live = 1;
            liveDb = 6;
            plot.captions = 0;
            resetGraph = 1;
            frameTime += 16;
            drawLevels(0, 0, w, h, rgb8(29,29,29), peak, rms);
            assert(!strcmp(plot.labels[0].text, "L -12 dBFS") &&
                   !strcmp(plot.labels[1].text, "R -18 dBFS"));
        }
    }
    // At compact height all of the available space is still the bar.
    display = FIXED_DISPLAY;
    liveDb = 0;
    work.sensitivity = 100;
    plot = (Plot){.data = pixels, .stride = 180, .right = 80, .bottom = 100};
    int marks[2] = {-1, -1};
    memset(pixels, 0, sizeof pixels);
    resetGraph = 1;
    frameTime += 16;
    drawLevels(0, 0, 80, 100, rgb8(29,29,29), peak, rms);
    for (int c = 0; c < 2; c++)
        for (int y = 0; y < 100; y++)
            if (pixels[y * 180 + (c ? 60 : 20)] == pixelValue(WHITE)) {
                marks[c] = y;
                break;
            }
    assert(marks[0] >= 0 && marks[1] > marks[0] && plot.captions == 0);
    printf("Levels: Fast response preserves 100/320/600%% sensitivity; narrow labels hidden; wide calibrated L/R -12/-18 dBFS; peak marker y=%d/%d\n",
           marks[0], marks[1]);
    display = savedDisplay;
    style = savedStyle;
    dynamics = savedDynamics;
    opt = savedOpt;
    work = savedWork;
    plot = savedPlot;
    levelFocus = savedFocus;
    liveDb = savedLive;
    resetGraph = savedReset;
    activePaint = MODE_COUNT;
}
static void dynamicsTest(void) {
    assert(validDynamics(dynamics));
    Dynamics bad = dynamics;
    bad.decayDb = 0;
    assert(!validDynamics(bad));
    double spectrum[4096];
    for (int i = 0; i < 4096; i++)
        spectrum[i] = -120.;
    assert(!dominantHz(spectrum, 4096, 48000));
    spectrum[0] = spectrum[3900] = 0;
    spectrum[100] = -18;
    double hz = dominantHz(spectrum, 4096, 48000);
    assert(fabs(hz - 585.9375) < .01);
    historyReset(&audioHistory, 48000);
    for (int i = 0; i < 160; i++)
        historyPush(&audioHistory, (Block){.high = {.05, .025}});
    stampFrequency(&audioHistory, hz);
    spectrum[900] = -10;
    historyPush(&audioHistory, (Block){.high = {1, 1}});
    stampFrequency(&audioHistory, dominantHz(spectrum, 4096, 48000));
    assert(audioHistory.blocks[3].hz == hz && audioHistory.blocks[160].hz > 5000);
    assert(waveInk(hz, .9, .1) == waveInk(hz, .1, .9));
    assert(waveInk(hz, .9, .1) != waveInk(5300, .9, .1));
    double avg = averagePeak(&audioHistory);
    assert(avg > .05 && avg < .051);
    display.live = 1;
    frameTime = 50;
    updateLiveLevel(avg);
    assert(fabs(liveDb) < 1e-6);
    for (int i = 0; i < 60; i++) {
        frameTime += 40;
        updateLiveLevel(avg);
    }
    assert(liveDb > 1.4 && liveDb < 1.59); // maximum 120% = +1.58 dB
    double before = liveDb;
    frameTime += 16;
    updateLiveLevel(1.);
    assert(fabs(liveDb - before) < .1);
    assert(waveExtent(1.) < waveExtent(2.) && waveExtent(2.) < waveExtent(10.) &&
           waveExtent(100.) * .27 < .49);
    display.live = 0;
    updateLiveLevel(0);
    assert(liveDb == 0);
    assert(barInk(.3, .5) != barInk(.8, .5));
    dynamics.reactiveBars = 1;
    assert(barInk(.3, .5) == barInk(.8, .5) && barInk(.3, .5) != barInk(.3, .7));
    dynamics.riseMs = 100;
    dynamics.decayDb = 40;
    assert(followDb(-30, -10, 50) > -30 && followDb(-30, -10, 50) < -10);
    assert(fabs(followDb(-15, -40, 100) + 19) < .001);
    dynamics = DEFAULT_DYNAMICS;
    historyReset(&audioHistory, 48000);
}
int main(void) {
    motionTest();
    // 10 ms packets sampled by a 165 Hz display, including frames between packets.
    ScopeClock clock = {0};
    int last = 0;
    for (int i = 0; i < 600; i++) {
        double now = 1000. + i * 1000. / 165;
        int end = (int)(now / 10) * 480;
        int position = end - scopeLag(&clock, end, 48000, now, 2048);
        assert(position <= end && position >= end - 2048);
        if (i) assert(abs(position - last - 291) < 10);
        last = position;
    }
    style = automatic;
    opt = defaults;
    options = standard;
    dynamicsTest();
    assert(visualValid(style) && validSettings(opt) && validOptions(options));
    assert(sizeof(Settings) == 88 && sizeof(Options) == 24);
    plot = (Plot){.data = frame, .stride = 200, .right = 200, .bottom = 100};
    mode = LEVELS;
    options.extra[0] = WAVEFORM + 1;
    options.extra[1] = STEREO + 1;
    opt.meters = 0;
    legacyWorkspace();
    selectMeters();
    assert(meterCount == 3 && showing(STEREO) && showing(WAVEFORM) && showing(LEVELS));
    commitOrder();
    assert(opt.meters && mode == LEVELS);
    flipMeter(LEVELS);
    assert(!opt.meters && mode == WAVEFORM);
    assert(validWorkspace(work));
    activePaint = WAVEFORM;
    assert(color(0) == 0xffffff && color(1) == pixelValue(0x5140be));
    work.paint[WAVEFORM].reverse = 1;
    assert(color(1) == 0xffffff);
    activePaint = MODE_COUNT;
    assert(levelPosition(-6) - levelPosition(-12) > .15);
    assert(levelPosition(-72) == 0 && levelPosition(0) == 1);
    frameTime += 1000;
    updateLevelFocus(.01);
    assert(levelPosition(-40) - levelPosition(-46) > .15);
    work.sensitivity = 100;
    assert(fabs(levelPosition(-36) - .5) < 1e-6);
    work.sensitivity = 320;
    frameTime += 1000;
    updateLevelFocus(0);
    for (int i = 0; i < 2; i++) {
        double hz = i ? 6000 : 200;
        historyReset(&audioHistory, 48000);
        for (int k = 0; k < 480; k++) {
            double value = .1 * sin(6.283185307179586 * hz * k / 48000);
            historySample(&audioHistory, (double[]){value, -value});
        }
        assert(fabs(brightness(audioHistory.blocks + 1, 48000) - hz) < .01);
    }
    plot.captions = 0;
    drawLevels(0, 0, 32, 90, 0, (double[]){1, 1}, (double[]){.1, .1});
    assert(!plot.captions);
    work.paint[LEVELS] = (Paint){CUSTOM, 0, {0x112233, 0x123abc, 0x445566}};
    activePaint = LEVELS;
    assert(color(0) == 0x112233 && color(1) == 0x445566);
    activePaint = WAVEFORM;
    assert(color(1) == 0xffffff);
    activePaint = MODE_COUNT;
    work = INITIAL_WORKSPACE;
    assert(validLayout(layout));
    assert(!validLayout((Arrangement){.shape = DOWN + 1}));
    assert(!validLayout((Arrangement){.columns = {1001}}));
    options = studio;
    mode = SCOPE;
    selectMeters();
    assert(meterCount == 4 && showing(WAVEFORM));
    flipMeter(SPECTRUM);
    flipMeter(VU);
    assert(meterCount == 6);
    flipMeter(LONG_TRACE);
    flipMeter(LEVELS);
    selectMeters();
    assert(meterCount == 8 && showing(LEVELS) && showing(LONG_TRACE));
    flipMeter(LONG_TRACE);
    flipMeter(LEVELS);
    flipMeter(SCOPE);
    assert(meterCount == 5 && mode == STEREO);
    flipMeter(VU);
    flipMeter(SPECTRUM);
    flipMeter(WAVEFORM);
    flipMeter(STEREO);
    flipMeter(SPECTROGRAM);
    assert(meterCount == 1);
    options = standard;
    displayTest();
    heatTest();
    waveformSurge();
    joinedWaveform();
    fixedReferences();
    quietFloorReference();
    levelResponseAndReadout();
    uint32_t pink = rgb8(236, 0, 165), lime = rgb8(100, 255, 104);
    for (int i = 0; i <= 100; i++) {
        double h, s, v;
        toHsv(vivid(i / 100., pink, 0, lime, 0), &h, &s, &v);
        assert(s > .58 && v > .91);
    }
    assert(vivid(.5, pink, 0x123456, lime, 1) == 0x123456);
    assert(hsv(0, 1, 1) == 255 && hsv(120, 1, 1) == 0xff00 && hsv(240, 1, 1) == 0xff0000);
    assert(fabs(frequencyAt(.5, 20, 20000, 0) - sqrt(400000)) < .01);
    assert(frequencyAt(.5, 20, 20000, 1) == 10010);
    assert(scopeStart(samples, 8192, 960, 0, 0) == 7232);
    for (int i = 0; i < 16384; i++)
        samples[i] = sin(.1 * i);
    for (int i = 0; i < 4096; i++)
        db[i] = -72 + 40 * sin(.07 * i);
    trace = samples;
    traceFrames = 8192;
    // Opening quick controls may add captions, never move frequency lines.
    displayRate = 48000;
    rate = expanded = 0;
    opt.grid = opt.labels = 1;
    static uint32_t closed[200 * 100];
    memset(frame, 0, sizeof frame);
    drawSpectrum(4, 4, 192, 92, db, 4096, 0x111111);
    memcpy(closed, frame, sizeof frame);
    memset(frame, 0, sizeof frame);
    expanded = 1;
    drawSpectrum(4, 4, 192, 92, db, 4096, 0x111111);
    assert(!memcmp(frame, closed, sizeof frame));
    rate = 48000;
    for (int id = 0; id < MODE_COUNT; id++) {
        mode = id;
        tune = id;
        resetVisual(&style, id);
        selectMeters();
        assert(showing(id));
        assert(rowsFor(TUNE, 0)->title && modes[id]);
        for (int p = 0; p <= 6; p++) {
            memset(frame, 0, sizeof frame);
            plot.captions = 0;
            opt.palette = p;
            style.stereoView = p % 4;
            style.scopeChannel = p % 5;
            style.spectrum = p % 3;
            style.waveChannels = p % 4;
            frameTime += 60;
            traceEnd += 2880;
            if (!id)
                drawSpectrum(4, 4, 192, 92, db, 4096, 0x111111);
            else
                otherView(id, 4, 4, 192, 92, db, 4096, 0x111111);
            int lit = 0;
            for (int j = 0; j < 20000; j++)
                lit += frame[j] != 0;
            if (!lit) fprintf(stderr, "empty id=%d palette=%d\n", id, p);
            assert(lit > 0);
        }
    }
    historySilence(&audioHistory, 18000);
    puts("OK: portable C11 rendering, 8 meters, L/R isolation, HSV, RGB, frequency, scope, level colors, "
         "background blending and bounded Live gain");
    return 0;
}
