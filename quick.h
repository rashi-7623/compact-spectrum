// Both floating controls draw over the plot. Neither changes the window bounds.
static Motion reveal, highlights[6];
static double openness;
static void foldControls(int open) {
    if (locked) return;
    if (open && !expanded) reveal = (Motion){0, 1, clockMs(), &reveal};
    closingDrawer = !open && expanded;
    if (open) expanded = 1;
    repaint = 1;
}
static void advanceDrawer(void) {
    if (!expanded || locked) {
        closingDrawer = 0;
        openness = 0;
        return;
    }
    int moving = 0;
    openness = glide(&reveal, &reveal, !closingDrawer, clockMs(), uiMotion, &moving);
    if (moving)
        repaint = 1;
    else if (closingDrawer) {
        expanded = closingDrawer = 0;
        repaint = 1;
    }
}
static int buttonX(int id, int w) {
    if (id <= 1) return w - px(27 + 32 * id);
    int n = showing(SPECTRUM) ? 5 : 4;
    int index = id == QUICK_SETTINGS ? 0 : id == 3 ? 1 : id == QUICK_FOLD ? 2 : id == 4 ? 3 : n - 1;
    return w / 2 + (int)round((index - (n - 1) * .5) * px(38) * openness);
}
static int dockY(int h) { return h - px(23) - (int)round(px(10) * openness); }
static int action(int x, int y, int w, int h) {
    if (locked) return -1;
    if (abs(y - px(23)) <= px(15)) {
        for (int i = 0; i <= 1; i++)
            if (abs(x - buttonX(i, w)) < px(16)) return i;
    }
    if (abs(y - dockY(h)) > px(17)) return -1;
    if (openness < .8) return abs(x - w / 2) < px(25) ? QUICK_FOLD : -1;
    for (int i = 2; i <= QUICK_FOLD; i++) {
        if (i == 4 && !showing(SPECTRUM)) continue;
        if (abs(x - buttonX(i, w)) <= px(19)) return i;
    }
    return -1;
}
// Vector paths in logical pixels. No icon font or platform glyphs.
static void quickIcon(int x, int y, int id, COLORREF fg) {
    static const int paths[][18] = {{-5, -5, 5, 5},
                                    {-6, 0, 6, 0},
                                    {-2, -7, 7, 2, 4, 2, 0, 6, -6, 0, -2, -4, -2, -7},
                                    {-4, -6, -4, 6},
                                    {-8, 6, -3, -4, 0, 2, 4, -7, 8, 6},
                                    {-4, -6, 6, 0, -4, 6, -4, -6}};
    int weight = px(2);
    if (id == QUICK_SETTINGS) {
        for (int i = 0; i < 8; i++) {
            double a = i * .785398;
            pill(x + round(px(7) * cos(a)) - px(2), y + round(px(7) * sin(a)) - px(2), px(4), px(4), fg);
        }
        pill(x - px(7), y - px(7), px(14), px(14), fg);
        pill(x - px(4), y - px(4), px(8), px(8),
             uiTint(GRAPH_BG, opt.light ? RGB(231, 240, 241) : RGB(40, 45, 53), openness));
        return;
    }
    if (id == 3 && paused) id = 5;
    int n = ((int[]){2, 2, 7, 2, 5, 4})[id];
    POINT p[9];
    for (int j = 0; j < n; j++)
        p[j] = (POINT){x + px(paths[id][2 * j]), y + px(paths[id][2 * j + 1])};
    stroke(p, n, fg, id == 3 ? px(3) : weight);
    if (id == 0 || id == 3) {
        for (int i = 0; i < 2; i++)
            p[i].x = 2 * x - p[i].x;
        stroke(p, 2, fg, id == 3 ? px(3) : weight);
    }
    if (id == 2) {
        POINT pinLine[] = {{x - px(3), y + px(3)}, {x - px(7), y + px(7)}};
        stroke(pinLine, 2, fg, weight);
    }
}

static void drawStrip(int w, int h, int corner) {
    int cy = corner ? px(23) : dockY(h);
    int cx = corner ? w - px(43) : w / 2;
    int width = corner ? px(70) : px(46) + (int)round(px(showing(SPECTRUM) ? 154 : 116) * openness);
    int height = corner ? px(32) : px(24) + (int)round(px(18) * openness);
    COLORREF face = opt.light ? RGB(239, 243, 248) : RGB(30, 32, 42);
    COLORREF rim = opt.light ? RGB(210, 220, 231) : RGB(66, 70, 82);
    int quiet = corner && !expanded && !showHandle;
    if (quiet) face = GRAPH_BG;
    if (!quiet || opt.clear) glass(cx - width / 2, cy - height / 2, width, height, face, opt.light);
    const int active[] = {0, 0, pin, paused, hold, panel && IsWindowVisible(panel)};
    const char *hints[] = {"Close",
                           "Minimize",
                           pin ? "Unpin" : "Always on top",
                           paused ? "Resume" : "Freeze",
                           hold ? "Hide peaks" : "Show peaks",
                           "Settings"};
    double now = clockMs();
    int moving = 0;
    for (int i = corner ? 0 : 2; i <= (corner ? 1 : QUICK_FOLD); i++) {
        if (i == 4 && !showing(SPECTRUM)) continue;
        int x = buttonX(i, w);
        if (i == QUICK_FOLD) {
            if (hover == i) pill(x - px(15), cy - px(10), px(30), px(20), rim);
            int dy = (int)round(px(5) * (2 * openness - 1));
            if (dy)
                chevron(x, cy, 0, dy, px(2), WHITE);
            else
                pill(x - px(5), cy - px(1), px(10), px(2), WHITE);
            continue;
        }
        if (!corner && openness < .45) continue;
        double fade = corner ? 1 : unit((openness - .45) / .55);
        int hot = hover == i;
        double amount = glide(&highlights[i], &highlights[i], hot || active[i], now, uiMotion, &moving);
        COLORREF bg = active[i] ? (opt.light ? RGB(192, 240, 224) : RGB(24, 69, 58)) : rim;
        if (!i) bg = RGB(205, 48, 60);
        int r = px(corner ? 13 : 16);
        if (amount > 0) pill(x - r, cy - r, 2 * r, 2 * r, uiTint(face, bg, amount * fade));
        COLORREF fg = active[i] ? GREEN : !i && hot ? RGB(255, 255, 255) : WHITE;
        if (quiet) fg = DIM;
        quickIcon(x, cy - (hot && !corner ? px(1) : 0), i, uiTint(face, fg, fade));
        if (hot && !corner && openness > .95) {
            int len = px(i == 2 || i == 4 ? 110 : 84);
            pill(x - len / 2, cy - px(49), len, px(23), face);
            centeredText(x, cy - px(38), ui, WHITE, hints[i], TA_CENTER);
        }
    }
    if (moving) repaint = 1;
}
static void overlay(UiLayer *layer, int w, int h, int corner) {
    int width = px(corner ? 86 : 300), height = px(corner ? 43 : 84);
    int x = corner ? w - width : (w - width) / 2, y = corner ? 0 : h - height;
    HDC dest = dc;
    if (!beginLayer(layer, dest, width, height)) {
        drawStrip(w, h, corner);
        return;
    }
    // Preserve the live graph, wallpaper key and media behind rounded edges.
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchBlt(dc, 0, 0, width * 2, height * 2, dest, x, y, width, height, SRCCOPY);
    HFONT regular = ui;
    scale *= 2;
    ui = barFont;
    drawStrip(2 * width, 2 * height, corner);
    scale /= 2;
    ui = regular;
    endLayer(layer, dest, x, y);
}
static void drawDrawer(int w, int h) {
    if (locked) return;
    if (expanded || showHandle) overlay(&barLayer, w, h, 0);
    overlay(&cornerLayer, w, h, 1);
}
