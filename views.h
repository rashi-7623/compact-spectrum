static double waveHeight(double amplitude) {
    if (amplitude <= 0) return 0;
    if (display.waveLinear) return amplitude;
    if (!isfinite(amplitude)) return 0;
    return fmax(0., 1. - 20 * log10(amplitude) / display.waveFloor);
}
// Preserve the fixed reference height. Only the tip of each transient bends
// into the spare space, so neighboring history never changes its scale.
static double waveExtent(double input) {
    double value = waveHeight(input);
    double knee = display.live ? .8 : 1.;
    if (value <= knee) return value;
    double excess = value - knee;
    return knee + excess / (1 + excess / (.49 / .27 - knee));
}
static void drawWaveform(int l, int t, int w, int h, uint32_t grid) {
    int history = style.waveMs / 5;
    int tracks = style.waveChannels == 1 || style.waveChannels == 2 ? 1 : 2;
    static Zoom zoom;
    double gain = viewGain(&zoom, livePeak, style.waveGain * .01, frameTime, paused);
    // 100% is stored as 1000 for the original Linear trace size. On a dB
    // scale the same reference adds 0 dB, including Live's relative lift.
    if (!display.waveLinear) gain *= .1;
    double half = h * .27 / (style.waveChannels == 3 ? 2 : 1);
    for (int k = 0; k < tracks; k++) {
        int c = tracks == 2 ? k : style.waveChannels - 1;
        int base = t + h * (1 + 2 * k) / (2 * tracks);
        if (!style.waveChannels) base = t + h / 2;
        if (opt.grid && style.waveChannels) plotBox(l, base, w, 1, grid);
        for (int i = 0; i < w; i++) {
            double a = 0, b = 0, hz = 0, strongest = 0, bass = 0, depth = 0;
            for (int j = i * history / w; j < (i + 1) * history / w || j == i * history / w; j++) {
                Block q = audioHistory.blocks[(audioHistory.head + HISTORY - history + j) % HISTORY];
                double loud = fmax(-q.low[c], q.high[c]);
                if (loud > strongest) {
                    strongest = loud;
                    hz = dynamics.waveInk == BY_BRIGHTNESS ? brightness(&q, audioHistory.rate) : q.hz;
                    bass = q.colorBass;
                    depth = q.colorDepth;
                }
                a = fmin(a, q.low[c]);
                b = fmax(b, q.high[c]);
            }
            double level = fmax(-a, b);
            // The old Linear noise gate must not mask valid dB samples
            // above a lower user-selected dB floor.
            if (display.waveLinear ? level < .00001 : (!isfinite(level) || level <= 0.)) continue;
            uint32_t ink = candidateWaveInk(hz, level, i / (double)w, bass, depth);
            if (!style.waveChannels) {
                int height = (int)round(waveExtent(level * gain) * half);
                if (!height) continue;
                plotBox(l + i, c ? base : base - height, 1, height, ink);
            } else {
                int top = (int)round(waveExtent(b * gain) * half);
                int bottom = (int)round(waveExtent(-a * gain) * half);
                plotBox(l + i, base - top, 1, top + bottom, ink);
            }
        }
    }
    if (!style.waveChannels) plotBox(l, t + h / 2, w, 1, grid);
}
static void drawSpectrogram(int l, int t, int w, int h, const double *db, size_t n) {
    enum { W = 640, H = 256 };
    // Keep intensity history, not precolored pixels. A palette/theme change
    // can then recolor history without painting an opaque background.
    static uint8_t pixels[H][W * 2];
    static int at;
    static uint64_t tick;
    static int lastLow, lastHigh, lastRate, lastScale;
    uint64_t now = (uint64_t)frameTime;
    unsigned period = style.heatSpeed;
    if (lastLow != style.heatLow || lastHigh != style.heatHigh || lastRate != displayRate ||
        lastScale != style.heatScale) {
        memset(pixels, 0, sizeof pixels);
        lastLow = style.heatLow;
        lastHigh = style.heatHigh;
        lastRate = displayRate;
        lastScale = style.heatScale;
    }
    if (!paused && now - tick >= period) {
        // One column per selected time interval, independent of desktop/window refresh cadence.
        int columns = (int)min((now - tick) / period, W);
        if (!tick || now - tick > 1000) {
            columns = 1;
            tick = now;
        } else
            tick += columns * period;
        for (int i = 0; i < H; i++) {
            double f = frequencyAt(i / (double)H, style.heatLow, style.heatHigh, style.heatScale);
            double g = frequencyAt((i + 1.) / H, style.heatLow, style.heatHigh, style.heatScale);
            double a = -120;
            if (rate && f < displayRate / 2.)
                for (int k = bin(f, n); k <= bin(g, n); k++)
                    a = fmax(a, db[k]);
            uint8_t p = (uint8_t)round(unit((a + 120) / 120.) * 255);
            for (int offset = 0; offset < columns; offset++) {
                int col = (at + offset) % W;
                pixels[i][col] = pixels[i][col + W] = p;
            }
        }
        at = (at + columns) % W;
    }
    uint32_t ink[256] = {0};
    unsigned opacity[256] = {0};
    for (int i = 1; i < 256; i++) {
        double db = i * (120. / 255) - 120 + style.heatGain + liveDb;
        double u = unit((db + 96) / 96);
        double fade = unit(u * 1.55);
        opacity[i] = (unsigned)round(256 * fade * fade * (3 - 2 * fade));
        uint32_t c = (style.heatMap || work.paint[SPECTROGRAM].palette ||
                      gradientPreviewApplies(SPECTROGRAM, work.paint[SPECTROGRAM])) ? spectrumColor(db) : ember(u);
        ink[i] = pixelValue(c);
    }
    for (int row = 0; row < h; row++) {
        uint32_t *dest = plot.data + (size_t)(t + row) * plot.stride + l;
        const uint8_t *src = pixels[H - 1 - row * H / h] + at;
        for (int x = 0; x < w; x++) {
            int i = src[((x + 1) * W - 1) / w];
            unsigned alpha = opacity[i];
            if (!alpha) continue;
            if (transparentPlotPixel(dest[x])) {
                // A color-keyed desktop can only show or hide each pixel.
                if (alpha >= 48) dest[x] = solidPlotPixel(tint(ink[i], 96 + alpha * 160 / 256));
            } else if (alpha == 256)
                dest[x] = solidPlotPixel(ink[i]);
            else
                dest[x] = solidPlotPixel(tint(ink[i], alpha) + tint(dest[x], 256 - alpha));
        }
    }
}
static void drawStereo(int l, int t, int w, int h, uint32_t grid, const double *peak, double corr) {
    int x = l + w / 2, y = t + h / 2;
    char text[80];

    int fan = style.stereoView == 3;
    int d = fan ? min(w * .47, h * .88) : min(w, h) * .45;
    if (fan) {
        y = t + h - min(px(8), max(1, h / 10));
        d = min(d, y - t);
    }
    if (opt.grid && fan) {
        Vertex arc[49];
        for (int i = 0; i <= 48; i++) {
            double a = i * 3.14159265 / 48;
            arc[i] = (Vertex){x + round(d * cos(a)), y - round(d * sin(a))};
        }
        plotStroke(arc, 49, grid, 1);
        plotBox(x, y - d, 1, d, grid);
    } else if (opt.grid) {
        Vertex a[] = {{x - d, y}, {x, y - d}, {x + d, y}, {x, y + d}, {x - d, y}};
        plotStroke(a, 5, grid, 1);
        plotBox(x, y - d, 1, 2 * d, grid);
        plotBox(x - d, y, 2 * d, 1, grid);
    }
    static Zoom zoom;
    double gain = viewGain(&zoom, display.live ? livePeak : fmax(peak[0], peak[1]), style.stereoZoom * .01,
                           frameTime, paused);
    // Keep a stable subset of the audio timeline across packet boundaries.
    // Fade each point by its age; never accumulate stale pixels on the canvas.
    static ScopeClock clock;
    static int lag;
    int span = min(traceFrames * 9 / 10, displayRate * 85 / 1000);
    if (!paused) lag = scopeLag(&clock, traceEnd, displayRate, frameTime, traceFrames - span);
    int end = traceFrames - min(lag, traceFrames - span);
    int stride = max(1, (span + 2499) / 2500);
    int first = end - span;
    if (display.live) {
        // Limit overshoot during the Live response without rescaling Fixed mode.
        double strongest = 0;
        for (int i = first; i < end; i++)
            strongest = fmax(strongest, fmax(fabs(trace[i * 2]), fabs(trace[i * 2 + 1])));
        if (strongest * gain > 1.) gain = 1. / strongest;
    }
    int phase = (traceEnd % stride + first % stride + stride - traceFrames % stride) % stride;
    int size = style.stereoPoint;
#ifdef COMPACT_NATIVE_BACKGROUND
    MonoTiles *mono=&monoTiles[STEREO];static MonoDot dots[2500];int dotsCount=0;
    int adaptive=monoFrameActive&&mono->enabled&&monoApplicable(STEREO);
#endif
    for (int i = first + (stride - phase) % stride; i < end; i += stride) {
        double a = trace[2 * i], b = trace[2 * i + 1], level = fmax(fabs(a), fabs(b));
        if (level < 1e-6) continue;
        double dx, dy;
        if (fan) {
            // Fold opposite polarities upward. Mono sits on the vertical axis.
            double side = (b - a) * (a + b < 0 ? -1 : 1) * 1.65, mid = fabs(a + b);
            double r = d * sqrt(level * gain) / sqrt(side * side + mid * mid);
            dx = side * r;
            dy = mid * r;
        } else {
            dx = (style.stereoView == 2 ? 2 * a : (a - b) * (style.stereoView ? 1. : 1.5)) * d * .475 * gain;
            dy = (style.stereoView == 2 ? 2 * b : a + b) * d * .475 * gain;
        }
        int left = x + round(dx) - size / 2, top = y - round(dy) - size / 2;
        double life = (i - end + span + 1.) / span;
        unsigned alpha = round(255 * life * (1.45 - .45 * life));
        if (!alpha) continue;
#ifdef COMPACT_NATIVE_BACKGROUND
        if(adaptive){
            if(dotsCount<2500)dots[dotsCount++]=(MonoDot){left,top,size,alpha};
            continue;
        }
#endif
        uint32_t ink = pixelValue(levelColor(level));
        for (int py = max(t, top); py < min(t + h, top + size); py++) {
            uint32_t *row = plot.data + (size_t)py * plot.stride;
            for (int j = max(l, left); j < min(l + w, left + size); j++)
                row[j] = transparentPlotPixel(row[j]) ? (alpha < 32 ? row[j] : solidPlotPixel(tint(ink, alpha)))
                                            : solidPlotPixel(tint(ink, alpha) + tint(row[j], 256 - alpha));
        }
    }
#ifdef COMPACT_NATIVE_BACKGROUND
    if(adaptive){
        if(mono->anyHalo)for(int i=0;i<dotsCount;i++)monoDotHalo(mono,dots[i]);
        for(int i=0;i<dotsCount;i++)monoDotCore(mono,dots[i]);
    }
#endif
    if (expanded && opt.labels && h >= px(44) && w >= px(160)) {
        sprintf(text, "L     /     R      Correlation  %+.2f", corr);
        caption(x, t + h - px(16), 0, DIM, text, CENTER_TEXT);
    }
}
// At 100% the dB scale stays linear. Higher settings expand motion near
// the recent programme level, without changing the audio or the peak data.
static double levelFocus;
static void updateLevelFocus(double recent) {
    if (paused) return;
    double target = recent > .0001 ? fmin(36., fmax(0., -10 - 20 * log10(recent) - liveDb)) : 0;
    static double last;
    double dt = frameTime - last;
    levelFocus += (target - levelFocus) * (last && dt < 500 ? -expm1(-fmax(0, dt) / 850.) : 1);
    last = frameTime;
}
static double levelPosition(double db) {
    double strength = work.sensitivity * .01;
    double focus = levelFocus * unit((strength - 1) / 2);
    // Compress only the headroom so a strong beat still moves the marker.
    double adjusted = db + focus;
    if (focus > 0 && adjusted > -6) adjusted = -6 + 6 * (adjusted + 6) / (focus + 6);
    return pow(unit(1 - adjusted / style.rmsFloor), strength);
}
static void drawLevels(int l, int t, int w, int h, uint32_t grid, const double *peak, const double *rms) {
#ifdef COMPACT_NATIVE_BACKGROUND
    (void)grid; // Empty track inherits the actual background.
#endif
    static double rmsDb[2] = {-120, -120}, markerDb[2] = {-120, -120}, last;
    double dt = fmin(250., fmax(0., frameTime - last));
    int init = !last || frameTime - last > 500 || resetGraph;
    last = frameTime;
    // One narrow pair of meters. Heights are measured in dB relative to full scale.
    int step = style.rmsStyle ? 1 : max(3, px(4));
    int labels = opt.labels && h >= px(148) && w >= px(28);
#ifdef COMPACT_NATIVE_DOCK
    // The 128px dock plot cap leaves enough room for two 11px axis strings.
    // Keep calibrated readings when they fit inside the capped pair.
    int values = labels && w >= px(122);
#else
    int values = labels && w >= px(160);
#endif
    int height = max(1, h - (labels ? px(16) : 0));
    int bar = max(1, w / 2 - max(2, w / 12));
    for (int c = 0; c < 2; c++) {
        int x = l + w * (1 + 2 * c) / 4;
        int bottom = t + height;
        double db = 20 * log10(fmax(1e-6, rms[c]));
        double peakDb = 20 * log10(fmax(1e-6, peak[c]));
        if (init || !paused) {
            rmsDb[c] = init ? db : followDb(rmsDb[c], db, dt);
            markerDb[c] = init ? peakDb : followDb(markerDb[c], peakDb, dt);
        }
        double amount = levelPosition(rmsDb[c] + liveDb);
        peakDb = fmin(0., markerDb[c] + liveDb);
        int fill = round(height * amount);
#ifndef COMPACT_NATIVE_BACKGROUND
        plotBox(x - bar / 2, t, bar, height, grid);
#endif
        for (int i = 0; i < fill; i += step) {
            int size = min(fill - i, max(1, step - 1));
            uint32_t ink = barInk((i + size) / (double)height, amount);
            plotBox(x - bar / 2, bottom - i - size, bar, size, ink);
        }
        if (style.rmsPeaks && levelPosition(peakDb) > 0) {
            int marker = round((height - 2) * (1 - levelPosition(peakDb)));
#ifdef COMPACT_NATIVE_BACKGROUND
            MonoTiles *actual=&monoTiles[LEVELS];
            if(monoFrameActive&&actual->enabled){
                Vertex a[2]={{x-bar/2-1,t+marker},{x-bar/2+bar,t+marker}};
                Vertex b[2]={{a[0].x,a[0].y+1},{a[1].x,a[1].y+1}};
                if(actual->anyHalo){monoStrokePass(actual,a,2,1);monoStrokePass(actual,b,2,1);}
                monoStrokePass(actual,a,2,0);monoStrokePass(actual,b,2,0);
            }else
#endif
            plotBox(x - bar / 2 - 1, t + marker, bar + 2, 2, WHITE);
        }
        if (labels) {
            // Keep the measured RMS value independent of visual sensitivity
            // and Live gain. A slim pair keeps only the channel initials.
            char text[32];
            if (values)
                snprintf(text, sizeof text, "%c %.0f dBFS", c ? 'R' : 'L', rmsDb[c]);
            else
                snprintf(text, sizeof text, "%c", c ? 'R' : 'L');
            caption(x, bottom + px(2), 1, DIM, text, CENTER_TEXT);
        }
    }
}
// The same signed transfer applies to either channel. Keep the nominal
// Fixed amplitude linear, then ease only a high sample into headroom.
static double fixedScopeExtent(double sample) {
    double a = fabs(sample);
    if (a <= 1.) return .30 * sample;
    double extra = a - 1.;
    return copysign(.30 + .18 * extra / (.60 + extra), sample);
}
static void drawScope(int l, int t, int w, int h, uint32_t grid, const double *peak) {
    int y = t + h / 2;
    int len = min(traceFrames, max(2, displayRate * style.scopeMs / 1000));
    static ScopeClock clock;
    static int lag;
    if (!paused)
        lag = style.scopeTrigger ? 0 : scopeLag(&clock, traceEnd, displayRate, frameTime, traceFrames - len);
    lag = min(lag, traceFrames - len);
    int start = scopeStart(trace, traceFrames - lag, len, style.scopeChannel == 2, style.scopeTrigger);
    if (opt.grid) plotBox(l, y, w, 1, grid);
#ifdef COMPACT_NATIVE_BACKGROUND
    static Vertex lines[2][8192];int nonzero[2]={0};
    MonoTiles *mono=&monoTiles[SCOPE];int adaptive=monoFrameActive&&mono->enabled&&monoApplicable(SCOPE);
#else
    static Vertex line[8192];
#endif
    int layers = style.scopeChannel == 0 || style.scopeChannel == 4 ? 2 : 1;
    static Zoom zoom;
    double high = style.scopeChannel == 1   ? peak[0]
                  : style.scopeChannel == 2 ? peak[1]
                                            : fmax(peak[0], peak[1]);
    double gain = viewGain(&zoom, display.live ? livePeak : high, style.scopeGain * .01, frameTime, paused);
    // Only Live may fit the full visible span with a shared factor. Fixed
    // never changes an ordinary sample because another point is louder.
    double amplitude = h * .30 * gain;
    if (display.live) {
        double maxSample = 0;
        for (int i = start; i < start + len; i++) {
            double a = trace[2 * i], b = trace[2 * i + 1];
            double p = style.scopeChannel == 1   ? fabs(a)
                       : style.scopeChannel == 2 ? fabs(b)
                       : style.scopeChannel == 3 ? fabs(.5 * (a + b))
                                                 : fmax(fabs(a), fabs(b));
            maxSample = fmax(maxSample, p);
        }
        amplitude /= fmax(1., maxSample * gain * .30 / .48);
    }
    for (int k = 0; k < layers; k++) {
#ifdef COMPACT_NATIVE_BACKGROUND
        Vertex *line=lines[k];
#endif
        int c = style.scopeChannel == 2 ? 1 : k;
        for (int i = 0; i < len; i++) {
            const double *pair = trace + 2 * (start + i);
            double z = style.scopeChannel == 3 ? (pair[0] + pair[1]) * .5 : pair[c];
            if (style.scopeChannel == 4) z = (c ? -1 : 1) * fabs(z);
#ifdef COMPACT_NATIVE_BACKGROUND
            nonzero[k]|=fabs(z)>1e-6;
#endif
            double height = display.live ? amplitude * z : h * fixedScopeExtent(z * gain);
            line[i] = (Vertex){l + i * (w - 1) / (len - 1), y - round(height)};
        }
#ifdef COMPACT_NATIVE_BACKGROUND
        if(adaptive)continue;
#endif
        if (paletteId() == RAINBOW) {
            for (int i = 1; i < len; i++)
                plotStroke(line + i - 1, 2, color(i / (double)(len - 1)), 1);
        } else
            plotStroke(line, len, levelColor(style.scopeChannel == 3 ? high : peak[c]), 1);
    }
#ifdef COMPACT_NATIVE_BACKGROUND
    if(adaptive){
        if(mono->anyHalo)for(int k=0;k<layers;k++)if(nonzero[k])monoStrokePass(mono,lines[k],len,1);
        for(int k=0;k<layers;k++)if(nonzero[k])monoStrokePass(mono,lines[k],len,0);
    }
#endif
}
// Show signed sample extrema, not a mirrored envelope. Preserve narrow
// transients even when hundreds of samples collapse into one screen column.
static void drawLongTrace(int l, int t, int w, int h, uint32_t grid) {
    const double *history = longTrace ? longTrace : trace;
    int frames = longTrace ? longTraceFrames : traceFrames;
    int hz = longTrace ? longTraceRate : displayRate;
    if (!history || frames < 2) return;
    int len = traceSpan(frames, hz, work.traceMs);
    int center = t + h / 2;
    static Zoom traceZoom;
    double gain = .48 * h * work.traceGain / 100. * viewGain(&traceZoom, livePeak, 1., frameTime, paused);
    if (opt.grid) plotBox(l, center, w, 1, grid);
    int last = center;
    for (int x = 0; x < w; x++) {
        int first = x * len / w, end = max(first + 1, (x + 1) * len / w);
        double lo = 1e9, hi = -1e9;
        for (int i = first; i < end; i++) {
            const double *v = history + 2 * (frames - len + i);
            double a = work.traceChannel == 3 ? (v[0] + v[1]) * .5 : v[work.traceChannel == 2];
            double b = work.traceChannel ? a : v[1];
            lo = fmin(lo, fmin(a, b));
            hi = fmax(hi, fmax(a, b));
        }
#ifdef _WIN32
        // Exact silence uses only the optional muted grid, never signal ink.
        if (!lo && !hi) {
            last = center;
            continue;
        }
#endif
        int top = center - (int)round(fmin(h * .48, fmax(-h * .48, hi * gain)));
        int bottom = center - (int)round(fmin(h * .48, fmax(-h * .48, lo * gain)));
        int anchor = work.traceFill ? center : last;
        last = (top + bottom) / 2;
        top = min(top, anchor);
        bottom = max(bottom, anchor);
        plotBox(l + x, top, 1, bottom - top + 1, levelColor(fmax(fabs(lo), fabs(hi))));
    }
}
static void drawVU(int l, int t, int w, int h, const double *avg) {
    int y = t + h / 2;
    char text[80];
    int radius = min(w * .245, h * .85);
    // Place the typical peak near the reference, without moving the numeric reading.
    static Zoom vuZoom;
    double reference = pow(10., style.vuReference / 20.);
    double vuLift = meterLift(&vuZoom, livePeak / (10. * reference));
    for (int c = 0; c < 2; c++) {
        int cx = l + w * (1 + 2 * c) / 4, cy = y + radius * .44;
        for (int i = 0; i <= 60; i++) {
            double a = -1.05 + i * .035;
            double inner = i % 10 ? .91 : .84;
            Vertex pts[] = {{cx + radius * sin(a) * inner, cy - radius * cos(a) * inner},
                            {cx + radius * sin(a), cy - radius * cos(a)}};
            plotStroke(pts, 2, color(i / 60.), 2);
        }
        // Average-responding, sine calibrated. A -18 dB sine reads 0 VU.
        double vu = 20 * log10(fmax(1e-6, avg[c] * 1.5707963)) - style.vuReference;
        double a = 2.1 * unit((vu + vuLift + style.vuScale) / (style.vuScale + 3.)) - 1.05;
        Vertex needle[] = {{cx, cy}, {cx + .82 * radius * sin(a), cy - .82 * radius * cos(a)}};
        plotStroke(needle, 2, WHITE, px(2));
        if (expanded && opt.labels && h >= px(44) && w >= px(100)) {
            sprintf(text, "%c    %+.1f VU", c ? 'R' : 'L', vu);
            caption(cx, cy + 2, 0, DIM, text, CENTER_TEXT);
        }
    }
}
static void otherView(MeterMode mode, int l, int t, int w, int h, const double *db, size_t n, uint32_t grid) {
    if (mode == LONG_TRACE) {
        drawLongTrace(l, t, w, h, grid);
        return;
    }
    if (mode == WAVEFORM) {
        drawWaveform(l, t, w, h, grid);
        return;
    }
    if (mode == SPECTROGRAM) {
        drawSpectrogram(l, t, w, h, db, n);
        return;
    }
    Levels a = mode == VU || mode == LEVELS
                   ? historyWindow(&audioHistory, mode == VU ? style.vuTime : style.rmsTime)
                   : historyLevels(&audioHistory);
    switch (mode) {
    case STEREO:
        drawStereo(l, t, w, h, grid, a.peak, a.correlation);
        break;
    case LEVELS:
        drawLevels(l, t, w, h, grid, historyWindow(&audioHistory, dynamics.peakMs).peak, a.rms);
        break;
    case SCOPE:
        drawScope(l, t, w, h, grid, a.peak);
        break;
    case VU:
        drawVU(l, t, w, h, a.avg);
        break;
    default:
        break;
    }
}
