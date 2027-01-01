static int drawSpectrum(int l, int t, int width, int height, const double *db, size_t n, uint32_t grid) {
    int r = l + width, b = t + height, moving = 0;
    char s[40];
    int count =
        max(1, min(1024, width / (style.spectrum == 2 ? px(opt.spacing) : max(1, px(opt.spacing) / 3))));
    double lo = opt.low, hi = opt.high, ratio = hi / lo, span = opt.ceil - opt.floor;
    if (resetGraph || count != prevCount || (!rate && !paused)) {
        for (int i = 0; i < count; i++)
            bars[i] = peaks[i] = opt.floor;
        prevCount = count;
    }
    // Shift the calibrated dB range while keeping the frequency grid fixed.
    double lift = liveDb;
    int axes = expanded && !locked && opt.labels && height > px(50);
    int intervals = max(1, min(6, height / px(26)));
    int step = 1;
    int steps[] = {1, 2, 3, 5, 6, 10, 12, 16, 24, 32, 48, 60, 72, 96, 120, 132};
    for (int i = 0; i < 16; i++) {
        step = steps[i];
        if (step * intervals >= span) break;
    }
    for (int a = opt.ceil;; a = max(opt.floor, a - step)) {
        int y = t + round((opt.ceil - a) * height / span);
        if (a == opt.floor || b - y >= px(17)) {
            if (opt.grid) plotBox(l, y, width, 1, grid);
            sprintf(s, "%d", (int)round(a - lift));
            if (axes && b - y > px(18))
                caption(l + px(4), min(b - px(14), max(t, y - px(7))), 1,
                        opt.light ? rgb8(109, 117, 132) : rgb8(119, 125, 139), s, START_TEXT);
        }
        if (a == opt.floor) break;
    }
    int lastX = l;
    for (int i = -1; i <= 19; i++) {
        int hz = i < 0     ? opt.low
                 : i == 19 ? opt.high
                           : (int[]){20,  30,  40,   50,   70,   100,  150,  200,   300,  400,
                                     500, 700, 1000, 1500, 2000, 3000, 5000, 10000, 15000}[i];
        if (hz < lo || hz > hi) continue;
        int x = l + round(width * log(hz / lo) / log(ratio));
        if (i >= 0 && i != 19 && (x - lastX < px(50) || r - x < px(50))) continue;
        lastX = x;
        if (opt.grid) plotBox(x, t, 1, height, grid);
        if (hz % 1000 == 0)
            sprintf(s, "%dk", hz / 1000);
        else
            sprintf(s, "%d", hz);
        if (axes)
            caption(max(l + px(12), min(x, r - px(12))), b - px(13), 1,
                    opt.light ? rgb8(109, 117, 132) : rgb8(119, 125, 139), s, CENTER_TEXT);
    }
    static double lastDraw;
    double now = frameTime;
    double dt = fmin(0.15, (now - lastDraw) / 1000.0);
    double fall = opt.release * dt;
    double attack = options.smooth ? 1 - exp(-dt * 1000 / options.smooth) : 1;
    lastDraw = now;
    static Vertex ridge[1026], markers[1026];
    for (int i = 0; i < count; i++) {
        double f = lo * pow(ratio, (double)i / count), g = lo * pow(ratio, (i + 1.) / count);
        double value = opt.floor - fmax(0., lift);
        if ((rate || paused) && f < displayRate / 2.) {
            int first = max(1, (int)ceil(f * 2 * n / displayRate));
            int last = min((int)n - 1, (int)ceil(g * 2 * n / displayRate) - 1);
            if (first > last) {
                double p = fmin(n - 1., fmax(1, sqrt(f * g) * 2 * n / displayRate));
                int k = (int)p;
                value = fmax(value, db[k] + (p - k) * (db[min(n - 1, (size_t)k + 1)] - db[k]));
            }
            for (int k = first; k <= last; k++)
                value = fmax(value, db[k]);
        }
        value = value <= -119.99 || value < opt.gate ? opt.floor : fmax(opt.floor, value + lift);
        if (value > bars[i] && !paused) {
            double base = fmax(opt.gate, bars[i]);
            value = base + attack * (value - base);
        }
        bars[i] = fmin(opt.ceil, paused ? value : fmax(value, bars[i] - fall));
        if (bars[i] < opt.gate) bars[i] = opt.floor;
        peaks[i] = paused ? fmax(bars[i], peaks[i]) : fmax(bars[i], peaks[i] - fall * 0.24);
        if (peaks[i] < opt.gate) peaks[i] = opt.floor;
        int x = l + i * width / count, sw = l + (i + 1) * width / count - x - px(1);
        int bh = round(height * (bars[i] - opt.floor) / span),
            ph = round(height * (peaks[i] - opt.floor) / span);
        int mapped = style.map && !(gradientTarget == CSG_GLOBAL &&
                     gradientPreviewApplies(SPECTRUM, work.paint[SPECTRUM]));
        uint32_t col = mapped ? color(i / (double)max(1, count - 1)) : spectrumColor(bars[i]);
        if (col == rgb8(1, 2, 3)) col = rgb8(1, 2, 4);
        if (!paused && (bh > 0 || (hold && ph > 0))) moving = 1;
        if (style.spectrum == 2) {
            if (bh > 0) plotBox(x, b - bh, max(1, sw), bh, col);
            if (hold && ph > 0) plotBox(x, b - ph, max(1, sw), px(2), col);
        } else {
            int next = l + (i + 1) * width / count;
            ridge[i] = (Vertex){(x + next) / 2, b - bh};
            markers[i] = (Vertex){ridge[i].x, b - ph};
            if (!style.spectrum && bh > 0) plotColumn(x, b - bh, next - x, bh, col);
            if (i > 0 && (bh || ridge[i - 1].y < b)) {
                plotStroke(ridge + i - 1, 2, col, 1);
            }
        }
    }
    if (style.spectrum != 2 && count > 1) {
        if (hold) plotStroke(markers, count, opt.light ? rgb8(117, 99, 145) : rgb8(158, 143, 184), 1);
    }
    return moving;
}
