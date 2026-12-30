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
        assert(top > 54 && top <= 98 && columnHeight(198) < top);
    }
    display = FIXED_DISPLAY;
}
static void joinedWaveform(void) {
    // 0.1 at the new reference gain should occupy 27% of the full height on one side.
    assert(style.waveGain == 1000 && display.waveLinear);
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
    assert(visualValid(style) && validSettings(opt) && validOptions(options));
    assert(sizeof(Settings) == 88 && sizeof(Options) == 24);
    plot = (Plot){.data = frame, .stride = 200, .right = 200, .bottom = 100};
    mode = LEVELS;
    options.extra[0] = WAVEFORM + 1;
    options.extra[1] = STEREO + 1;
    opt.meters = 0;
    assert(migrateLevels() && opt.meters && mode == WAVEFORM);
    selectMeters();
    assert(meterCount == 2 && showing(STEREO) && !showing(LEVELS));
    options.extra[1] = LEVELS + 1;
    assert(migrateLevels() && !migrateLevels());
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
    puts("OK: portable C11 rendering, 7 meters, L/R isolation, HSV, RGB, frequency, scope, level colors, "
         "background blending and bounded Live gain");
    return 0;
}
