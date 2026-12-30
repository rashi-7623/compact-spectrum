// Owned settings window. Separate DPI scale keeps controls usable at every graph zoom.
static double panelScale = 1;
static int pt(int v) { return (int)round(panelScale * v); }
static HFONT textFont, fieldFont;
static int tab = 0, drag = -1, focused = -1, editing = -1;
static HWND input;
static WNDPROC editProc;
#include "controls.h"
static const char *tabs[] = {"Meters", "Appearance", "Placement", "Presets"};
static int scrollY, scrollDrag = -1;
static int rowCount(void) {
    if (tab == METERS) return MODE_COUNT + 5;
    Row *rows = rowsFor(tab, locked);
    int n = 0;
    while (rows[n].title)
        n++;
    if (tab == TUNE && tune == WAVEFORM && display.waveLinear) n--;
    return n;
}
static int listTop(void) { return tab == TUNE ? 101 : 51; }
static int rawY(int i) {
    if (tab == METERS) return i < 7 ? 62 + i * 39 : 367 + (i - 7) * 48;
    if (tab == TUNE) return 115 + i * 46;
    return 67 + i * 49;
}
static int rowY(int i) { return rawY(i) - scrollY; }
static int scrollMax(void) { return max(0, rawY(rowCount() - 1) + 44 - 405); }
static void scrollTo(int y) {
    scrollY = max(0, min(y, scrollMax()));
    InvalidateRect(panel, NULL, FALSE);
}
static int gainFactor(Row r) {
    return r.value == &style.waveGain || r.value == &style.stereoZoom || r.value == &style.scopeGain ||
                   r.value == &display.minimum || r.value == &display.maximum
               ? 10
               : 1;
}
static Row editRow, dragRow;
static int clamp(int x, int lo, int hi) { return max(lo, min(x, hi)); }
static Row rowAt(int i) {
    Row r = tab == METERS ? basics[i - MODE_COUNT] : rowsFor(tab, locked)[i];
    if (r.value == &display.minimum) r.max = display.maximum - 1;
    if (r.value == &display.maximum) r.min = display.minimum + 1;
    if (r.value == &style.heatLow) r.max = style.heatHigh - 1;
    if (r.value == &style.heatHigh) r.min = style.heatLow + 1;

    if (r.value == &opt.low) r.max = opt.high - 1;
    if (r.value == &opt.high) r.min = opt.low + 1;
    if (r.value == &opt.floor) r.max = min(0, opt.ceil - 1);
    if (r.value == &opt.ceil) r.min = max(-96, opt.floor + 1);
    if (r.value == &opt.width) r.min = round(px(520) / dpi);
    if (r.value == &opt.height) r.min = round(px(104) / dpi);
    return r;
}
static void refresh(void) {
    changed();
    InvalidateRect(panel, NULL, FALSE);
}
static void setValue(Row r, int v) {
    if (!r.value) return;
    *r.value = clamp(v, r.min, r.max);
    if (r.value == &display.waveLinear) scrollTo(scrollY);
    if (r.value == &opt.zoom) fonts();
    if (r.value == &opt.zoom || r.value == &opt.width || r.value == &opt.height)
        resizeMain(opt.width, opt.height);
    if (tab == TUNE &&
        (r.value == &opt.low || r.value == &opt.high || r.value == &opt.floor || r.value == &opt.ceil))
        resetGraph = 1;
    if (r.value == &opt.palette) mapPalette(opt.palette);
    if (tab == COLORS || tab == PLACEMENT) appearance();
    if (tab == PLACEMENT) checkDesktop = 0;
    refresh();
}
static void finishEdit(int commit) {
    if (editing < 0) return;

    editing = -1;
    char s[24], *end;
    GetWindowTextA(input, s, sizeof s);
    long v = strtol(s, &end, 10);
    ShowWindow(input, SW_HIDE);
    if (commit && end != s && !*end) setValue(editRow, clamp((int)v, -99999, 99999) * gainFactor(editRow));
    InvalidateRect(panel, NULL, FALSE);
}
static LRESULT CALLBACK handleEdit(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_ESCAPE || wp == VK_TAB)) {
        finishEdit(wp != VK_ESCAPE);
        SetFocus(panel);
        return 0;
    }
    if (m == WM_KILLFOCUS) finishEdit(1);
    return CallWindowProcW(editProc, h, m, wp, lp);
}
static void segment(int x, int y, int width, const char *s, int active) {
    int left = pt(x), widthPx = pt(x + width - 4) - left, top = pt(y), height = pt(y + 30) - top;
    COLORREF face = active ? (opt.light ? RGB(241, 241, 241) : RGB(26, 64, 60))
                           : (opt.light ? RGB(240, 240, 240) : RGB(39, 39, 39));
    pill(left, top, widthPx, height, face);
    centeredText(left + widthPx / 2, top + height / 2, textFont, active ? GREEN : WHITE, s, TA_CENTER);
}
// Device-independent coordinates shared by painting and input.
#include "tools.h"
// Shared feedback for pointer and keyboard input. Repaint only while in motion.
static Motion switches[16], navMotion, entrance, choices[16];
static int slideDirection;
static double panelTime;
static void switchControl(int idx, const void *key, int on, int cy) {
    double t = glide(&switches[idx], key, !!on, panelTime, uiMotion, &panelMoving);
    COLORREF track = uiTint(opt.light ? RGB(185, 185, 185) : RGB(78, 78, 78),
                            opt.light ? RGB(0, 168, 116) : RGB(20, 192, 141), t);
    int x = pt(tab == METERS && idx < MODE_COUNT ? 362 : 419), y = pt(cy - 13);
    int size = pt(22), left = x + pt(2) + (int)round(t * pt(20));
    pill(x, y, pt(46), pt(26), track);
    pill(left, y + pt(3), size, size, uiTint(track, RGB(0, 0, 0), .26));
    pill(left, y + pt(2), size, size, RGB(255, 255, 255));
}
#include "picker.h"
static const char *descriptions[MODE_COUNT] = {
    "Frequency levels", "Stereo history",     "Frequency over time", "Width and correlation",
    "Right edge",       "Live stereo signal", "Calibrated average"};
static void meterGlyph(int i, int y, COLORREF ink) {
    int x = pt(34);
    y = pt(y);
    int heights[] = {6, 13, 18, 9, 4};
    if (i == SPECTRUM || i == WAVEFORM || i == SPECTROGRAM) {
        for (int k = 0; k < 5; k++) {
            int h = pt(heights[k]);
            int left = x + pt(k * 4);
            if (i == SPECTROGRAM) {
                for (int j = 0; j < 3; j++)
                    box(left, y + pt(4 * j - 6), pt(3), pt(3), color(((k * 2 + j * 3) % 7) / 6.));
            } else
                box(left, i == SPECTRUM ? y + pt(9) - h : y - h / 2, pt(3), h, color(k / 4.));
        }
    } else if (i == LEVELS) {
        for (int k = 0; k < 2; k++)
            for (int j = 0; j < 5 - k; j++)
                box(x + pt(j * 4), y + pt(k * 7 - 6), pt(3), pt(5), color(j / 4.));
    } else {
        POINT dots[25];
        for (int j = 0; j < 25; j++) {
            double a = j * 6.283185 / 24;
            dots[j] = (POINT){x + pt(i == STEREO ? round(9 + 8 * sin(a)) : round(18. * j / 24)),
                              y + pt(round(7 * sin(a * (i == STEREO ? 2 : 1))))};
            if (i == VU)
                dots[j] = (POINT){x + pt(round(9 - 9 * cos(a / 2))), y + pt(round(5 - 10 * sin(a / 2)))};
        }
        stroke(dots, 25, ink, pt(2));
        if (i == VU) {
            POINT arrow[] = {{x + pt(9), y + pt(7)}, {x + pt(13), y - pt(1)}};
            stroke(arrow, 2, ink, pt(2));
        }
    }
}
// Display order is independent of the palette IDs stored in older presets.
static const int paletteOrder[] = {0, 1, 2, 5, 6, 3, 4};
static int choiceIndex(int *value) {
    if (value == &opt.palette)
        for (int i = 0; i < 7; i++)
            if (paletteOrder[i] == *value) return i;
    return *value;
}
static void animatedChoices(Motion *motion, int *value, const char **names, int count, int y, int start,
                            int end) {
    double width = ((double)end - start) / count;
    double pos = glide(motion, value, choiceIndex(value), panelTime, uiMotion, &panelMoving);
    pill(pt(start), pt(y), pt(end - 4 - start), pt(30), opt.light ? RGB(236, 236, 236) : RGB(34, 34, 34));
    pill(pt(start) + (int)round(pos * width * panelScale), pt(y), pt((int)round(width) - 4), pt(30),
         opt.light ? RGB(255, 255, 255) : RGB(65, 65, 65));
    for (int j = 0; j < count; j++)
        centeredText(pt((int)round(start + width * (j + .5) - 2)), pt(y + 15), textFont,
                     j == choiceIndex(value) ? WHITE : DIM, names[j], TA_CENTER);
}
static int hoveredRow = -1, keyboardFocus, hoverX;
static void paintModes(void) {
    selectMeters();
    for (int i = 0; i < MODE_COUNT; i++) {
        int cy = rowY(i) + 15;
        int on = i == LEVELS ? opt.meters : showing(i);
        if (hoveredRow == i)
            pill(pt(12), pt(cy - 20), pt(459), pt(40), opt.light ? RGB(234, 234, 234) : RGB(37, 37, 37));
        meterGlyph(i, cy, on ? WHITE : DIM);
        centeredText(pt(68), pt(cy), textFont, on ? WHITE : DIM, modes[i], 0);
        centeredText(pt(199), pt(cy), textFont, DIM, descriptions[i], 0);
        switchControl(i, modes[i], on, cy);
        chevron(pt(448), pt(cy), pt(5), 0, pt(2), DIM);
    }
    int y = rowY(7) - 27;
    box(pt(20), pt(y - 9), pt(443), 1, opt.light ? RGB(221, 221, 221) : RGB(47, 47, 47));
    centeredText(pt(21), pt(y + 8), textFont, DIM, "Display", 0);
    if (!scrollY) {
        centeredText(pt(439), pt(y + 8), textFont, DIM, "Layout & grid", TA_RIGHT);
        POINT down[] = {{pt(446), pt(y + 6)}, {pt(451), pt(y + 11)}, {pt(456), pt(y + 6)}};
        stroke(down, 3, DIM, pt(2));
    }
}
static void choiceGroup(int y, int n, const char **names, int chosen) {
    for (int j = 0; j < n; j++) {
        int start = n == 7 ? 101 : 156;
        int x = start + (468 - start) * j / n;
        segment(x, y, start + (468 - start) * (j + 1) / n - x, names[j], chosen == j);
    }
}
static void settingGlyph(const int *value, int cy) {
    int x = pt(29), y = pt(cy), r = pt(8), w = pt(2);
    if (value == &opt.light) {
        if (opt.light) {
            pill(x - pt(4), y - pt(4), pt(8), pt(8), WHITE);
            for (int i = 0; i < 8; i++)
                pill(x + round(cos(i * .785398) * r) - pt(1), y + round(sin(i * .785398) * r) - pt(1), w, w,
                     WHITE);
        } else {
            pill(x - r, y - r, r * 2, r * 2, WHITE);
            pill(x - pt(3), y - pt(10), pt(14), pt(14), BG);
        }
    } else if (value == &display.live) {
        if (display.live) {
            POINT a[] = {{x - r, y},         {x - pt(4), y}, {x - pt(2), y - r},
                         {x + pt(2), y + r}, {x + pt(4), y}, {x + r, y}};
            stroke(a, 6, WHITE, w);
        } else {
            pill(x - pt(5), y - r, pt(10), pt(12), WHITE);
            pill(x - pt(3), y - r + w, pt(6), pt(10), BG);
            pill(x - pt(7), y - pt(1), pt(14), pt(9), WHITE);
            box(x - pt(1), y + w, w, pt(3), BG);
        }
    } else {
        POINT a[] = {{x - r, y - r}, {x + r, y - r}, {x + r, y + r}, {x - r, y + r}, {x - r, y - r}};
        stroke(a, 5, DIM, w);
        if (value != &layout.shape || layout.shape != DOWN) box(x - pt(1), y - r, w, 2 * r, DIM);
        if (value != &layout.shape || layout.shape != ACROSS) box(x - r, y - pt(1), 2 * r, w, DIM);
    }
}
static void paintRow(Row row, int y, int idx) {
    int icon = row.value == &opt.grid || row.value == &display.live || row.value == &opt.light ||
               row.value == &layout.shape;
    if (icon) settingGlyph(row.value, y + 15);
    centeredText(pt(icon ? 51 : 20), pt(y + 15), textFont, WHITE, row.title, 0);
    switch (row.kind) {
    case VALUE: {
        int val = clamp(*row.value, row.min, row.max);
        double f = row.min == row.max ? 0
                   : row.logarithmic  ? log((double)val / row.min) / log((double)row.max / row.min)
                                      : (val - row.min) / (double)(row.max - row.min);
        int length = round(204 * f);
        pill(pt(164), pt(y + 13), pt(204), pt(5), opt.light ? RGB(214, 214, 214) : RGB(63, 63, 63));
        if (length) pill(pt(164), pt(y + 13), pt(length), pt(5), GREEN);
        int radius = drag == idx ? 9 : 8;
        pill(pt(163 + length - radius), pt(y + 14 - radius), pt(radius * 2 + 2), pt(radius * 2 + 2),
             opt.light ? RGB(150, 150, 150) : RGB(89, 89, 89));
        pill(pt(164 + length - radius), pt(y + 15 - radius), pt(radius * 2), pt(radius * 2),
             RGB(255, 255, 255));
        char number[32];
        sprintf(number, "%d%s", (int)round(val / (double)gainFactor(row)), row.suffix);
        if (row.value == &opt.gate && val == -120) strcpy(number, "Off");
        segment(382, y, 86, number, 0);
        break;
    }
    case CHOICES: {
        animatedChoices(&choices[idx], row.value, row.names, row.n, y, row.n == 7 ? 101 : 156,
                        row.value == &display.live ? 405 : 468);
        if (row.value == &display.live) chevron(pt(448), pt(y + 15), pt(5), 0, pt(2), DIM);
        break;
    }
    case SCENE:
        choiceGroup(y, 4, (const char *[]){"Default", "Studio", "Ambient", "Live"}, -1);
        break;
    case SIZES:
        choiceGroup(y, 3, (const char *[]){"Strip", "Compact", "Default"}, -1);
        break;
    case TOGGLE:
        switchControl(idx, row.value, *row.value, y + 15);
        break;
    case LOGIN:
        switchControl(idx, &startsAtLogin, startsAtLogin, y + 15);
        break;
    case PLACE:
        choiceGroup(y, 2, (const char *[]){"Window", "Desktop"}, locked);
        break;
    case GRADIENT:
        for (int x = 0; x < pt(308); x++) {
            double d = fmax(0, pt(10) - min(x, pt(308) - 1 - x));
            int half = round(sqrt(fmax(0, pt(10) * pt(10) - d * d)));
            box(pt(157) + x, pt(y + 15) - half, 1, half * 2, color(x / (double)pt(307)));
        }
        break;
    case SWATCHES:
        choiceGroup(y, 3, (const char *[]){"Low", style.useMid ? "Mid" : "+ Mid", "High"}, -1);
        for (int j = 0; j < 3; j++)
            if (j != 1 || style.useMid)
                pill(pt(166 + 104 * j), pt(y + 8), pt(14), pt(14),
                     j == 0   ? opt.start
                     : j == 1 ? style.mid
                              : opt.end);
        break;
    case MEDIA:
        segment(156, y, 192, *background ? "Replace..." : "Choose...", mediaShown());
        segment(348, y, 120, "Remove", 0);
        break;
    case EQUALIZE:
        segment(156, y, 312, "Equal sizes", 0);
        break;
    case SLOTS:
        for (int k = 0; k < 3; k++)
            segment(156 + 44 * k, y, 44, ((const char *[]){"1", "2", "3"})[k], slot == k);
        segment(288, y, 90, "Save", 0);
        segment(378, y, 90, "Load", 0);
        break;
    }
}
// Pointer help is transient. It never changes the keyboard selection.

static int hintAt(int x, int y) {
    if (y < listTop() || y >= 405 || x < 16 || x >= 470) return -1;
    for (int i = 0; i < rowCount(); i++)
        if (y >= rowY(i) - 4 && y <= rowY(i) + 34) return i;
    return -1;
}
static const char *panelHint(void) {
    int i = hoveredRow >= 0 ? hoveredRow : focused;
    static const char *overview[] = {"Switch meters on or off. Open a row for advanced settings.",
                                     "Choose a palette. Edit opens the custom color picker.",
                                     "Choose a window or lock the graph to your desktop.",
                                     "Choose a starting layout or save your own.",
                                     "Point to a setting to see how it works.",
                                     "Fixed holds the scale. Live follows the music."};
    if (i < 0 || i >= rowCount()) return overview[tab];
    static const char *meters[] = {"See which frequencies are loudest, from bass to treble.",
                                   "Follow the left and right channels over time.",
                                   "Read frequency vertically and time from left to right.",
                                   "Centered dots mean mono. Wider patterns mean more stereo.",
                                   "Bars show average loudness. Thin lines mark peaks.",
                                   "See the shape of the signal over a few milliseconds.",
                                   "A slower needle shows the average signal level.",
                                   "Fixed keeps the scale steady. Live follows peaks."};
    if (tab == METERS && i < MODE_COUNT) {
        if (i != LEVELS && meterCount == 1 && showing(i))
            return "Keep one graph visible. Enable another before removing it.";
        return meters[i];
    }
    if (tab == PRESETS && i == 1 && focused == 1) return presetHint;
    Row r = rowAt(i);
    if (r.kind == EQUALIZE) return "Reset the pane dividers without changing the meter order.";
    if (r.value == &layout.shape) return "Drag a graph to swap it. Drag its edge to resize it.";
    if (r.value == &opt.grid) return "Show reference lines on all graphs that support them.";
    if (r.value == &opt.labels) return "Show axis labels with the quick controls.";
    if (r.value == &style.heatLow || r.value == &opt.low) return "The lowest frequency shown, in hertz.";
    if (r.value == &style.heatHigh || r.value == &opt.high) return "The highest frequency shown, in hertz.";
    if (r.value == &style.scopeChannel) return "Both overlays the channels. Mix combines them into one.";
    if (r.value == &style.waveChannels) return "L / R shows left above the line and right below.";
    if (r.value == &style.waveColor) return "Use color to show loudness or the age of the sound.";
    if (r.value == &style.heatScale)
        return hoverX < 156    ? "Log spaces octaves evenly. Linear spaces Hz. Mel follows pitch."
               : hoverX >= 364 ? "Mel follows perceived pitch, with more room for low tones."
               : hoverX >= 260 ? "Linear gives every 100 Hz the same amount of space."
                               : "Log gives each octave equal space, making bass easier to see.";
    if (r.value == &opt.floor) return "The quietest level visible at the bottom of the plot.";
    if (r.value == &display.live)
        return hoverX > 405 ? "Advanced: adjust the speed and limits of Live scaling." : meters[7];
    if (r.value == &style.scopeGain || r.value == &style.waveGain || r.value == &style.stereoZoom)
        return display.live ? "Switch to Fixed to use this gain. Live adjusts it for you."
                            : "Resize the graph without changing playback volume.";
    static const struct {
        const char *name, *help;
    } hints[] = {{"Theme", "Choose a light or dark background for the app."},
                 {"Palette", "Choose a color scheme. Edit opens your custom colors."},
                 {"Gradient", "Preview the palette. Choose Edit to customize colors."},
                 {"Custom colors", "Set the start, optional midpoint and end colors."},
                 {"Grid", "Show reference lines behind the graph."},
                 {"Labels on expand", "Show values while the quick controls are open."},
                 {"Background", "Choose a picture or video behind the graph."},
                 {"Placement", "Desktop locks the graph behind your open windows."},
                 {"Window size", "Apply a preset window size."},
                 {"Width", "Set the window width in pixels."},
                 {"Height", "Set the window height in pixels."},
                 {"Opacity", "Fade the entire window, including the graph."},
                 {"Transparent plot", "Let the desktop show through empty parts of the plot."},
                 {"UI scale", "Resize the controls and text."},
                 {"Desktop opacity", "Fade the desktop visualization."},
                 {"Protect icons", "Leave space around desktop shortcuts."},
                 {"Screen inset", "Move the graph in from the edges."},
                 {"Quick setup", "Apply a starting layout and its display settings."},
                 {"Edge meter", "Show the small L and R volume bars on the right."},
                 {"My presets", "Save or recall your own layouts."},
                 {"Start at sign-in", "Open Compact when you sign in."},
                 {"Min. live gain", "Limit how far Live can zoom out."},
                 {"Max. live gain", "Limit how far Live can zoom in."},
                 {"Response", "Longer times make automatic zoom more gradual."},
                 {"Color trim", "Shift the colors without changing playback volume."},
                 {"UI motion", "Animate controls, follow the system or turn motion off."},
                 {"Shape", "Choose a filled curve, a thin line or bars."},
                 {"Color by", "Show loudness or frequency with color."},
                 {"Rise time", "Shorter times show sudden sounds sooner."},
                 {"Decay", "Higher values let the peaks fall faster."},
                 {"Threshold", "Hide sounds quieter than this level."},
                 {"Peak markers", "Mark the loudest recent levels."},
                 {"Spacing", "Adjust the space between frequency samples."},
                 {"Maximum level", "Set the top of the level scale."},
                 {"Peak readout", "Show the strongest frequency and level when expanded."},
                 {"History", "Show more or less time in the same width."},
                 {"Amplitude", "Linear follows peaks. dB makes quiet sounds more visible."},
                 {"dB floor", "Hide sounds below this level on the dB scale."},
                 {"Color map", "Use Ember or the palette from Appearance."},
                 {"Column time", "Shorter times move the image faster."},
                 {"Gain", "Brighten quiet details in the spectrogram."},
                 {"Projection", "Fan opens upward. XY plots left against right."},
                 {"Point size", "Larger dots are easier to see from a distance."},
                 {"RMS window", "Longer averages make the volume bars steadier."},
                 {"Minimum level", "Set the bottom of the volume bars."},
                 {"Style", "Choose continuous bars or separate segments."},
                 {"Time span", "Show more milliseconds to see more cycles."},
                 {"Trigger", "Rising edge steadies repeating tones. Free run scrolls."},
                 {"0 VU reference", "Set the sine level that reads 0 VU."},
                 {"Averaging", "Longer times slow the needle."},
                 {"Scale below zero", "Choose how much of the quiet range to show."}};
    for (size_t n = 0; n < sizeof hints / sizeof *hints; n++)
        if (!strcmp(r.title, hints[n].name)) return hints[n].help;
    return overview[tab];
}
static void paintPanel(HWND h) {
    PAINTSTRUCT ps;
    HDC out = BeginPaint(h, &ps);
    RECT a;
    GetClientRect(h, &a);
    if (!beginLayer(&panelLayer, out, a.right, a.bottom)) {
        EndPaint(h, &ps);
        return;
    }
    panelScale *= 2;
    a.right *= 2;
    a.bottom *= 2;
    box(0, 0, a.right, a.bottom, BG);
    box(0, pt(47), a.right, 1, opt.light ? RGB(220, 220, 220) : RGB(49, 49, 49));

    panelTime = clockMs();
    panelMoving = 0;
    if (picking) {
        double reveal = glide(&entrance, &entrance, 1, panelTime, uiMotion, &panelMoving);
        SetViewportOrgEx(dc, 0, (int)round(pt(14) * (1 - reveal)), NULL);
        paintPicker();
        SetViewportOrgEx(dc, 0, 0, NULL);
    } else {
        if (tab >= TUNE) {
            chevron(pt(27), pt(24), -pt(5), 0, pt(2), GREEN);
            centeredText(pt(44), pt(24), textFont, GREEN, "Meters", 0);
            centeredText(pt(243), pt(24), textFont, WHITE, tab == DISPLAY ? "Live scale" : "Advanced",
                         TA_CENTER);
        } else {
            pill(pt(12), pt(5), pt(462), pt(38), opt.light ? RGB(235, 235, 235) : RGB(27, 27, 27));
            double pos = glide(&navMotion, &tab, tab, panelTime, uiMotion, &panelMoving);
            pill(pt(16) + (int)round(pt(114) * pos), pt(9), pt(112), pt(30),
                 opt.light ? RGB(255, 255, 255) : RGB(56, 56, 56));
            for (int j = 0; j < TAB_COUNT; j++)
                centeredText(pt(72 + 114 * j), pt(24), textFont, j == tab ? WHITE : DIM, tabs[j], TA_CENTER);
        }
        double reveal =
            glide(&entrance, &entrance, 1, panelTime, uiMotion && editing < 0 && drag < 0, &panelMoving);
        int shift = (int)round(pt(11) * slideDirection * (1 - reveal));
        SetViewportOrgEx(dc, shift, 0, NULL);
        if (tab == TUNE) {
            meterGlyph(tune, 76, WHITE);
            centeredText(pt(70), pt(76), textFont, WHITE, modes[tune], 0);
            chevron(pt(382), pt(76), -pt(5), 0, pt(2), WHITE);
            chevron(pt(437), pt(76), pt(5), 0, pt(2), WHITE);
        }
        scrollY = min(scrollY, scrollMax());
        int clip = SaveDC(dc);
        IntersectClipRect(dc, 0, pt(listTop()), pt(486), pt(405));
        if (tab == METERS) paintModes();
        for (int i = tab == METERS ? MODE_COUNT : 0; i < rowCount(); i++)
            paintRow(rowAt(i), rowY(i), i);
        if (keyboardFocus && focused >= 0 && focused < rowCount()) {
            int y = rowY(focused);
            RECT rect = {pt(13), pt(y - 3), pt(472), pt(y + 33)};
            DrawFocusRect(dc, &rect);
        }
        RestoreDC(dc, clip);
        SetViewportOrgEx(dc, 0, 0, NULL);
        if (scrollMax()) {
            int track = 405 - listTop(), thumb = track * track / (track + scrollMax());
            int top = listTop() + scrollY * (track - thumb) / scrollMax();
            pill(pt(477), pt(top), pt(4), pt(thumb), opt.light ? RGB(175, 175, 175) : RGB(86, 86, 86));
        }
        box(pt(18), pt(407), pt(450), 1, opt.light ? RGB(213, 213, 213) : RGB(51, 51, 51));
        if (tab == COLORS && *background && (hoveredRow == 4 || (hoveredRow < 0 && focused == 4))) {
            RECT path = {pt(19), pt(417), pt(466), pt(443)};
            SetTextAlign(dc, TA_LEFT);
            SetTextColor(dc, DIM);
            SelectObject(dc, textFont);
            DrawTextW(dc, background, -1, &path, DT_PATH_ELLIPSIS | DT_SINGLELINE | DT_NOPREFIX);
        } else
            label(pt(20), pt(418), textFont, DIM, panelHint(), 0);
        segment(18, 458, 111, tab == TUNE ? "Reset meter" : tab == DISPLAY ? "Reset scale" : "Reset view", 0);
        if (saveFailed) centeredText(pt(241), pt(473), textFont, DIM, "Save failed", TA_CENTER);
        segment(363, 458, 105, "Done", 1);
    }
    panelScale /= 2;
    endLayer(&panelLayer, out, 0, 0);
    EndPaint(h, &ps);
}
static void slide(int x) {
    Row r = dragRow;
    double f = clamp(x - 164, 0, 204) / 204.;
    int unit = gainFactor(r);
    double value = r.logarithmic ? r.min * pow((double)r.max / r.min, f) : r.min + (r.max - r.min) * f;
    setValue(r, unit * round(value / unit));
}
static void selectSection(int id) {
    finishEdit(1);
    drag = -1;
    focused = -1;
    scrollY = 0;
    if (tab >= TUNE) navMotion.key = NULL;
    if (tab != id || !IsWindowVisible(panel)) {
        slideDirection = id > tab ? 1 : -1;
        entrance = (Motion){0, 1, clockMs(), &entrance};
    }
    hoveredRow = -1;
    tab = id;
    tune = mode;
    InvalidateRect(panel, NULL, FALSE);
}
static void resetMeter(void) {
    if (tune == SPECTRUM) {
        opt.low = 20;
        opt.high = 20000;
        opt.floor = -96;
        opt.ceil = 0;
        opt.release = defaults.release;
        opt.grid = defaults.grid;
        opt.spacing = 6;
        opt.gate = -120;
        hold = 1;
        opt.info = defaults.info;
        options.smooth = 0;
    }
    if (tune == WAVEFORM) {
        display.waveLinear = FIXED_DISPLAY.waveLinear;
        display.waveFloor = FIXED_DISPLAY.waveFloor;
    }
    resetVisual(&style, tune);
    resetGraph = 1;
    refresh();
}
static void scene(int id) {
    display = FIXED_DISPLAY;
    style = automatic;
    options = standard;
    layout = (Arrangement){0};
    changeMode(SPECTRUM);
    resetMeter();
    opt.grid = id != 2;
    mapPalette(defaults.palette);
    if (id == 0) {
        options = studio;
        mode = SCOPE;
        opt.meters = 1;
    }
    if (id == 1) {
        options.extra[0] = WAVEFORM + 1;
        options.extra[1] = STEREO + 1;
        opt.meters = 1;
    }
    if (id == 3) {
        display.live = 1;
        options.extra[0] = STEREO + 1;
        options.extra[1] = SCOPE + 1;
        options.extra[2] = WAVEFORM + 1;
    }
    if (id == 2) {
        hold = 0;
        options.smooth = 90;
        style.desktopOpacity = 48;
    }
    appearance();
    refresh();
}
static void scrollPointer(int y) {
    int track = 405 - listTop(), thumb = track * track / (track + scrollMax());
    if (track > thumb) scrollTo(MulDiv(y - listTop() - scrollDrag, scrollMax(), track - thumb));
}
static void panelClick(int x, int y) {
    SetFocus(panel);
    finishEdit(1);
    if (picking) {
        pickerClick(x, y);
        return;
    }
    if (x >= 470 && y >= listTop() && y < 405 && scrollMax()) {
        int track = 405 - listTop(), thumb = track * track / (track + scrollMax());
        int delta = y - listTop() - scrollY * (track - thumb) / scrollMax();
        scrollDrag = delta >= 0 && delta < thumb ? delta : thumb / 2;
        SetCapture(panel);
        scrollPointer(y);
        return;
    }
    if (y >= 5 && y < 45 && x >= 19 && x < 469) {
        if (tab < TUNE)
            selectSection((x - 16) / 114);
        else if (x < 130)
            selectSection(METERS);
        return;
    }
    if (y >= 458 && y <= 488) {
        if (x >= 363 && x < 468) SendMessageW(panel, WM_CLOSE, 0, 0);
        if (x >= 18 && x <= 126) {
            if (tab == DISPLAY) {
                Display reset = FIXED_DISPLAY;
                reset.live = display.live;
                reset.colorTrim = display.colorTrim;
                reset.waveLinear = display.waveLinear;
                reset.waveFloor = display.waveFloor;
                display = reset;

                refresh();
                return;
            }
            if (tab == TUNE) {
                resetMeter();
                return;
            }
            if (MessageBoxW(panel,
                            L"Reset visuals, remove the background and unlock the desktop? Presets and "
                            L"sign-in are kept.",
                            L"Reset Compact", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
                return;
            loadMedia(L"");
            setLock(0);
            mode = SCOPE;
            layout = (Arrangement){0};
            opt = defaults;
            display = FIXED_DISPLAY;
            options = studio;
            style = automatic;
            focused = -1;
            hold = 1;
            if (pin != opt.pinned) toggle(2);
            appearance();
            fonts();
            resizeMain(opt.width, opt.height);
            resetGraph = 1;
            refresh();
        }
        return;
    }

    if (tab == TUNE && y >= 59 && y < 96) {
        if (x >= 357 && x < 467) {
            tune = (tune + MODE_COUNT + (x < 412 ? -1 : 1)) % MODE_COUNT;
            slideDirection = x < 412 ? -1 : 1;
            entrance = (Motion){0, 1, clockMs(), &entrance};
            scrollY = 0;
            focused = hoveredRow = -1;
            InvalidateRect(panel, NULL, FALSE);
        }
        return;
    }
    if (tab == METERS && !scrollY && x >= 335 && y >= 334 && y < 363) {
        hoveredRow = focused = -1;
        scrollTo(scrollMax());
        return;
    }
    int i = hintAt(x, y);
    if (i < 0 || x >= 468) return;
    if (tab == METERS && i < MODE_COUNT) {
        if (x >= 337 && x < 421) {
            focused = i;
            flipMeter(i);
            selectMeters();
            resetGraph = 1;
            refresh();
        } else {
            selectSection(TUNE);
            tune = i;
        }
        return;
    }
    if (tab == METERS && i == 7 && (x < 156 || x >= 405)) {
        selectSection(DISPLAY);
        return;
    }
    Row r = rowAt(i);
    if (r.kind == TOGGLE || r.kind == LOGIN) {
        focused = i;
        if (r.kind == TOGGLE)
            setValue(r, !*r.value);
        else {
            changeStartup(!startsAtLogin);
            InvalidateRect(panel, NULL, FALSE);
        }
        return;
    }
    if (x < (r.n == 7 ? 101 : 156)) return;
    focused = i;
    int k = (x - 156) / 104;
    switch (r.kind) {
    case VALUE:
        if (x >= 382) {
            editing = i;
            editRow = r;
            char number[24];
            sprintf(number, "%d", (int)round(*r.value / (double)gainFactor(r)));
            SetWindowTextA(input, number);
            SetWindowPos(input, HWND_TOP, pt(382), pt(rowY(i)), pt(84), pt(30), SWP_SHOWWINDOW);
            SetFocus(input);
            SendMessageW(input, EM_SETSEL, 0, -1);
        } else {
            dragRow = r;
            drag = i;
            SetCapture(panel);
            slide(x);
        }
        break;
    case CHOICES: {
        int start = r.n == 7 ? 101 : 156;
        int j = (x - start) * r.n / ((r.value == &display.live ? 405 : 468) - start);
        if (r.value == &opt.palette) j = paletteOrder[clamp(j, 0, 6)];
        if (r.value == &opt.palette && j == 4)
            pickerOpen(0);
        else
            setValue(r, j);
        break;
    }
    case GRADIENT:
        return;
    case SWATCHES:
        pickerOpen(k);
        break;
    case MEDIA:
        if (x < 348)
            chooseMedia();
        else
            loadMedia(L"");
        break;
    case SIZES:
        opt.width = (int[]){600, 990, defaults.width}[k];
        opt.height = (int[]){115, 345, defaults.height}[k];
        resizeMain(opt.width, opt.height);
        break;
    case PLACE:
        setLock(x >= 312);
        break;
    case SCENE:
        scene((x - 156) / 78);
        break;
    case EQUALIZE:
        equalize();
        break;
    case SLOTS:
        presetHint = presetHelp;
        if (x < 288)
            slot = (x - 156) / 44;
        else
            preset(x < 378);
        break;
    }
    refresh();
}
static void panelKey(int key) {
    int count = rowCount();
    if (key == VK_UP || key == VK_DOWN) {
        focused = focused < 0 ? (key == VK_DOWN ? 0 : count - 1)
                              : (focused + count + (key == VK_DOWN ? 1 : -1)) % count;
        if (rowY(focused) < listTop() + 5)
            scrollTo(rawY(focused) - listTop() - 8);
        else if (rowY(focused) > 365)
            scrollTo(rawY(focused) - 365);
        InvalidateRect(panel, NULL, FALSE);
        return;
    }
    if (tab == TUNE && (key == VK_PRIOR || key == VK_NEXT)) {
        panelClick(key == VK_NEXT ? 435 : 380, 74);
        return;
    }
    if (focused < 0 || focused >= count) return;
    if (rowY(focused) < listTop() || rowY(focused) > 365) scrollTo(rawY(focused) - listTop() - 8);
    int d = key == VK_LEFT ? -1 : key == VK_RIGHT ? 1 : 0;
    if (!d && key != VK_RETURN && key != VK_SPACE) return;
    int i = focused;
    if (tab == METERS && i < MODE_COUNT) {
        if (key == VK_RETURN || key == VK_RIGHT) {
            selectSection(TUNE);
            tune = i;
        } else {
            flipMeter(i);
            selectMeters();
            resetGraph = 1;
            refresh();
        }
        return;
    }
    if (tab == METERS && i == 7) {
        if (key == VK_RETURN)
            selectSection(DISPLAY);
        else {
            display.live = d ? d > 0 : !display.live;
            refresh();
        }
        return;
    }
    Row r = rowAt(i);
    int x = d < 0 ? 180 : d > 0 ? 430 : 300;
    switch (r.kind) {
    case VALUE:
        if (d) {
            setValue(r, *r.value + d * gainFactor(r) * (GetKeyState(VK_SHIFT) < 0 ? 10 : 1));
            return;
        }
        x = 405;
        break;
    case CHOICES:
        if (d) {
            int next = clamp(choiceIndex(r.value) + d, 0, r.n - 1);
            setValue(r, r.value == &opt.palette ? paletteOrder[next] : next);
            return;
        }
        x = r.n == 7 ? 101 + (choiceIndex(r.value) * 2 + 1) * 367 / 14 : 156 + (*r.value * 2 + 1) * 156 / r.n;
        break;
    case SCENE:
        x = d > 0 ? 429 : d < 0 ? 273 : key == VK_SPACE ? 351 : 195;
        break;
    case SLOTS:
        x = d ? 160 + 44 * clamp(slot + d, 0, 2) : key == VK_SPACE ? 305 : 410;
        break;
    case TOGGLE:
    case LOGIN:
        if (d && (d > 0) == !!(r.kind == LOGIN ? startsAtLogin : *r.value)) return;
        break;
    case PLACE:
        if (!d) x = locked ? 185 : 410;
        break;
    case MEDIA:
        if (d) return;
        break;
    default:
        break;
    }
    panelClick(x, rowY(i) + 12);
}
static void fitPanel(HWND h, UINT target, RECT anchor) {
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &mi);
    RECT a = mi.rcWork, b = {0};
    AdjustWindowRectExForDpi(&b, WS_CAPTION | WS_SYSMENU | WS_POPUP, FALSE, 0, target);
    int dx = b.right - b.left, dy = b.bottom - b.top;
    panelScale = fmin(target / 96., fmin((a.right - a.left - dx) / 486., (a.bottom - a.top - dy) / 505.));
    HFONT old = textFont, previous = fieldFont;
    textFont = CreateFontA(-pt(28), 0, 0, 0, 500, 0, 0, 0, 0, 0, 0, 4, 0, "Segoe UI");
    fieldFont = CreateFontA(-pt(14), 0, 0, 0, 500, 0, 0, 0, 0, 0, 0, 4, 0, "Segoe UI");
    SendMessageW(input, WM_SETFONT, (WPARAM)fieldFont, 0);
    if (old) DeleteObject(old);
    if (previous) DeleteObject(previous);
    int w = pt(486) + dx, height = pt(505) + dy;
    SetWindowPos(h, NULL, clamp(anchor.left, a.left, a.right - w),
                 clamp(anchor.top, a.top, a.bottom - height), w, height, SWP_NOACTIVATE | SWP_NOZORDER);
}
static LRESULT CALLBACK panelProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (moveEvent(h, m, wp, lp)) return 0;
    switch (m) {
    case WM_DPICHANGED:
        if (input) {
            finishEdit(1);
            fitPanel(h, LOWORD(wp), *(RECT *)lp);
        }
        return 0;
    case WM_PAINT:
        paintPanel(h);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_CLOSE:
        panelMoving = 0;
        memset(switches, 0, sizeof switches);
        navMotion.key = NULL;
        if (picking) pickerClose(0);
        repaint = 1;
        finishEdit(1);
        saveSettings();
        hidingSettings = 1;
        ShowWindow(h, SW_HIDE);
        hidingSettings = 0;
        if (!locked) SetFocus(window);
        return 0;
    case WM_LBUTTONDOWN:
        keyboardFocus = 0;
        panelClick(round(GET_X_LPARAM(lp) / panelScale), round(GET_Y_LPARAM(lp) / panelScale));
        return 0;
    case WM_MOUSEWHEEL:
        if (!picking && drag < 0 && scrollDrag < 0) {
            finishEdit(1);
            if (!keyboardFocus) focused = -1;
            scrollTo(scrollY - MulDiv(GET_WHEEL_DELTA_WPARAM(wp), 68, WHEEL_DELTA));
            POINT pos = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(h, &pos);
            hoverX = round(pos.x / panelScale);
            hoveredRow = hintAt(hoverX, round(pos.y / panelScale));
        }
        return 0;
    case WM_MOUSELEAVE:
        hoveredRow = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (scrollDrag >= 0) {
            scrollPointer(round(GET_Y_LPARAM(lp) / panelScale));
            return 0;
        }
        if (picking) {
            pickerMove(round(GET_X_LPARAM(lp) / panelScale), round(GET_Y_LPARAM(lp) / panelScale));
            return 0;
        }
        if (drag >= 0)
            slide(round(GET_X_LPARAM(lp) / panelScale));
        else {
            int next = hintAt(round(GET_X_LPARAM(lp) / panelScale), round(GET_Y_LPARAM(lp) / panelScale));
            int oldX = hoverX;
            hoverX = round(GET_X_LPARAM(lp) / panelScale);
            if (next != hoveredRow || (next >= 0 && oldX != hoverX)) {
                if (next >= 0 && hoveredRow < 0) {
                    TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE, h, 0};
                    TrackMouseEvent(&track);
                }
                hoveredRow = next;
                InvalidateRect(h, NULL, FALSE);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        scrollDrag = -1;
        if (picking) pickerRelease();
        if (drag >= 0) InvalidateRect(h, NULL, FALSE);
        drag = -1;
        ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        scrollDrag = -1;
        if (picking) pickerRelease();
        drag = -1;
        return 0;
    case WM_KEYDOWN:
        keyboardFocus = 1;
        hoveredRow = -1;
        if (picking) {
            pickerKey((int)wp);
            return 0;
        }
        if (wp >= '1' && wp < '1' + MODE_COUNT) {
            if (tab == TUNE) {
                tune = wp - '1';
                scrollY = 0;
                focused = -1;
            }
            changeMode(wp - '1');
            return 0;
        }
        if (tab >= TUNE && (wp == VK_BACK || wp == VK_ESCAPE || wp == VK_TAB)) {
            int previous = tab == DISPLAY ? 7 : tune;
            selectSection(METERS);
            focused = previous;
            if (rowY(previous) > 365) scrollTo(rawY(previous) - 365);
            return 0;
        }
        if (wp == VK_TAB) {
            drag = -1;
            ReleaseCapture();
            selectSection((tab + (GetKeyState(VK_SHIFT) < 0 ? TAB_COUNT - 1 : 1)) % TAB_COUNT);
            return 0;
        }
        if (wp == VK_ESCAPE || wp == 'S')
            SendMessageW(h, WM_CLOSE, 0, 0);
        else
            panelKey(wp);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static void openPanel(void) {
    if (panel && IsWindowVisible(panel)) {
        SendMessageW(panel, WM_CLOSE, 0, 0);
        return;
    }
    if (!panel) {
        WNDCLASSW wc = {0};
        wc.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101));
        wc.lpfnWndProc = panelProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = L"CompactControls";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        RegisterClassW(&wc);
        DWORD style = WS_CAPTION | WS_SYSMENU | WS_POPUP;
        RECT a = {0, 0, pt(486), pt(505)};
        AdjustWindowRect(&a, style, FALSE);
        panel = CreateWindowExW(0, wc.lpszClassName, L"Compact   /   Settings", style, 0, 0, a.right - a.left,
                                a.bottom - a.top, window, NULL, wc.hInstance, NULL);
        if (!panel) return;
        input = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 0, 0,
                                0, 0, panel, NULL, wc.hInstance, NULL);
        editProc = (WNDPROC)SetWindowLongPtrW(input, GWLP_WNDPROC, (LONG_PTR)handleEdit);
        appearance();
    }
    RECT r, p;
    GetWindowRect(window, &r);
    selectSection(METERS);
    checkStartup();
    fitPanel(panel, GetDpiForWindow(window), r);
    GetWindowRect(panel, &p);
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi);
    RECT a = mi.rcWork;
    int w = p.right - p.left, h = p.bottom - p.top;
    int y = r.bottom + pt(8);
    if (y + h > a.bottom) y = r.top - h - pt(8);
    int x = clamp(r.right - w, a.left, a.right - w);
    if (locked) {
        x = a.right - w - pt(12);
        y = a.top + (a.bottom - a.top - h) / 2;
    } else if (r.right + pt(8) + w <= a.right) {
        x = r.right + pt(8);
        y = r.top;
    } else if (r.left - pt(8) - w >= a.left) {
        x = r.left - w - pt(8);
        y = r.top;
    } else if (y < a.top)
        y = (a.top + a.bottom - h) / 2;
    SetWindowPos(panel, HWND_TOP, clamp(x, a.left, a.right - w), clamp(y, a.top, a.bottom - h), 0, 0,
                 SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(panel);
    SetFocus(panel);
    InvalidateRect(panel, NULL, FALSE);
}
