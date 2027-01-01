// Owned settings window. Separate DPI scale keeps controls usable at every graph zoom.
static double panelScale = 1;
static int pt(int v) { return (int)round(panelScale * v); }
static HFONT textFont, fieldFont;
static int tab = 0, drag = -1, focused = -1, editing = -1;
static HWND input;
static WNDPROC editProc;
#include "controls.h"
#include "settings_layout.h"
static HFONT heading, smallFont;
static int gainFactor(Row r) {
    return r.value == &style.waveGain || r.value == &style.stereoZoom || r.value == &style.scopeGain ||
                   r.value == &display.minimum || r.value == &display.maximum
               ? 10
               : 1;
}
static Row editRow, dragRow;
static int clamp(int x, int lo, int hi) { return max(lo, min(x, hi)); }
static Row rowAt(int i) {
    Row r = sheet.items[i].row;
    if (r.value == &display.minimum) r.max = display.maximum - 1;
    if (r.value == &display.maximum) r.min = display.minimum + 1;
    if (r.value == &style.heatLow) r.max = style.heatHigh - 1;
    if (r.value == &style.heatHigh) r.min = style.heatLow + 1;

    if (r.value == &opt.low) r.max = opt.high - 1;
    if (r.value == &opt.high) r.min = opt.low + 1;
    if (r.value == &opt.floor) r.max = min(0, opt.ceil - 1);
    if (r.value == &opt.ceil) r.min = max(-96, opt.floor + 1);
    if (r.value == &opt.width) r.min = round(px(265) / dpi);
    if (r.value == &opt.height) r.min = round(px(104) / dpi);
    return r;
}
static void refresh(void) {
    changed();
    InvalidateRect(panel, NULL, FALSE);
}
static void setValue(Row r, int v) {
    if (!r.value || !rowEnabled(r)) return;
    if(r.value==&layout.shape){setDockShape(clamp(v,r.min,r.max));refresh();return;}
    *r.value = clamp(v, r.min, r.max);
    if(backgroundRow(r))backgroundEdited=1;
    if (r.value == &display.waveLinear || r.value == &display.live) {
        measureSheet();
        resetGraph = 1;
    }
    if (r.value == &opt.zoom) fonts();
    if (r.value == &dock.depth || (r.value == &opt.zoom && dock.anchor)) snapTo(dock.anchor, -1);
    if (!dock.anchor && (r.value == &opt.zoom || r.value == &opt.width || r.value == &opt.height))
        resizeMain(opt.width, opt.height);
    if (tab == TUNE &&
        (r.value == &opt.low || r.value == &opt.high || r.value == &opt.floor || r.value == &opt.ceil))
        resetGraph = 1;
    if (r.value == &style.heatMap && !v) {
        work.paint[SPECTROGRAM] = (Paint){0};
        gradientClear(SPECTROGRAM);
    }
    if (r.value == &opt.palette) mapPalette(opt.palette);
    if (tab == COLORS || tab == PLACEMENT) appearance();
#ifdef COMPACT_DESKTOP_FIXTURE
    if(r.value==&style.desktopMargin&&(locked||deskPending))desktopStop("Screen inset changed. Choose Desktop again to verify the new bounds.",1);
#else
    if (tab == PLACEMENT) checkDesktop = 0;
#endif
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
    if (m == WM_MOUSEWHEEL) return SendMessageW(panel, m, wp, lp);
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
    "Stereo levels",    "Live stereo signal", "Calibrated average",  "Wide sample view"};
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
static int hoveredRow = -1, keyboardFocus, hoverX, removeSelected;
static void paintModes(void) {
    selectMeters();
    for (int i = 0; i < MODE_COUNT; i++) {
        int cy = rowY(i) + 15;
        int on = showing(i);
        if (hoveredRow == i)
            pill(pt(10), pt(cy - 29), pt(462), pt(58), opt.light ? RGB(239, 239, 239) : RGB(36, 36, 36));
        meterGlyph(i, cy, on ? WHITE : DIM);
        centeredText(pt(65), pt(cy - 10), textFont, WHITE, modes[i], 0);
        centeredText(pt(65), pt(cy + 10), smallFont, DIM, descriptions[i], 0);
        switchControl(i, modes[i], on, cy);
        chevron(pt(447), pt(cy), pt(5), 0, pt(2), DIM);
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
static double effectiveLongMs(int *hz) {
    *hz = paused ? (longTraceRate ? longTraceRate : displayRate) : (rate ? rate : displayRate);
    if (!*hz) return -1;
    int capacity = longTrace ? LONG_TRACE_CAPACITY : traceFrames;
    return traceSpan(capacity, *hz, work.traceMs) * 1000. / *hz;
}
static int emberMap(int meter) {
    return meter == SPECTROGRAM && !style.heatMap && work.paint[SPECTROGRAM].palette == SHARED;
}
static void paletteLabel(int id, char *text, size_t n) {
    int paint = work.paint[id].palette == INK ? MONO : work.paint[id].palette;
    int direction = work.paint[id].reverse ^ (paint == SHARED ? gradientGlobalReverse() : 0);
    const char *reverse = direction ? " / Rev" : "";
    if (emberMap(id))
        snprintf(text, n, "Ember map");
    else if (paint == SHARED)
        snprintf(text, n, "Shared (%s)%s", paintNames[opt.palette + 1], reverse);
    else
        snprintf(text, n, "%s%s", paintNames[paint], reverse);
}
// UI samples show the actual selected ramp, without tinting the signal colors.
static COLORREF displayedRamp(int meter, double t) {
    if (emberMap(meter)) return ember(t);
    int previous = activePaint;
    activePaint = meter;
    COLORREF c = color(t);
    activePaint = previous;
    return c;
}
static void paintRamp(int meter, int x, int y, int w, int h) {
    int edge = max(1, pt(1)), left = pt(x), top = pt(y);
    int width = pt(w), height = pt(h), inside = width - 2 * edge;
    box(left, top, width, height, rampFrame());
    if (inside < 2 || height <= 2 * edge) return;
    for (int i = 0; i < inside; i++)
        box(left + edge + i, top + edge, 1, height - 2 * edge, displayedRamp(meter, i / (double)(inside - 1)));
}
static void paintRow(Row row, int y, int idx) {
    if (!rowEnabled(row)) {
        centeredText(pt(20), pt(y + 15), textFont, DIM, row.title, 0);
        centeredText(pt(312), pt(y + 15), textFont, DIM, disabledReason(row), TA_CENTER);
        return;
    }
    int icon = row.value == &opt.grid || row.value == &display.live || row.value == &opt.light ||
               row.value == &layout.shape;
    if (icon) settingGlyph(row.value, y + 15);
    int hz;
    double actual = row.value == &work.traceMs ? effectiveLongMs(&hz) : -1;
    if (actual >= 0 && actual + .05 < work.traceMs) {
        char detail[32];
        snprintf(detail, sizeof detail, "Actual %.1f ms", actual);
        centeredText(pt(20), pt(y + 6), textFont, WHITE, row.title, 0);
        centeredText(pt(20), pt(y + 26), fieldFont, DIM, detail, 0);
    } else
        centeredText(pt(icon ? 51 : 20), pt(y + 15), textFont, WHITE, row.title, 0);
    switch (row.kind) {
    case MONITOR: {
        Screens s = screens();
        char name[72] = "Select a display";
        if (s.count) {
            RECT r = s.info[s.current].rcMonitor;
            sprintf(name, "Display %d      %ld x %ld      %s", s.current + 1, r.right - r.left,
                    r.bottom - r.top, s.info[s.current].dwFlags & MONITORINFOF_PRIMARY ? "Main" : "");
        }
        segment(156, y, 312, name, 0);
        chevron(pt(445), pt(y + 15), pt(4), 0, pt(2), DIM);
        break;
    }
    case ANCHOR:
        for (int j = 0; j < 9; j++) {
            int x = 156 + 104 * (j % 3), top = y + 36 * (j / 3 - 1);
            int selected = dock.anchor == anchors[j];
            segment(x, top, 104, "", selected);
            if (anchors[j] == FREE)
                centeredText(pt(x + 50), pt(top + 15), textFont, selected ? GREEN : WHITE, "Free", TA_CENTER);
            else
                zoneIcon(pt(x + 50), pt(top + 15), j, pt(4), selected ? GREEN : WHITE);
        }
        break;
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
        animatedChoices(&choices[idx], row.value, row.names, row.n, y, row.n == 7 ? 101 : 156, 468);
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
#ifdef COMPACT_DESKTOP_FIXTURE
        segment(156, y, 156, "Window", !locked);
        { int left=pt(312),width=pt(464)-left,top=pt(y),height=pt(y+30)-top;
          pill(left,top,width,height,opt.light?RGB(240,240,240):RGB(39,39,39));
          centeredText(left+width/2,top+height/2,textFont,DIM,"Desktop unavailable",TA_CENTER); }
#else
        choiceGroup(y, 2, (const char *[]){"Window", "Desktop"}, locked);
#endif
        break;
    case STREAM:
        segment(156, y, 312, "Rainbow  /  Levels  /  Long trace", 0);
        break;
    case ADVANCED:
        segment(156, y, 312, advancedOpen[tune] ? "Hide details" : "Show details", 0);
        // A visual disclosure uses the same whole row click and keyboard route.
        { int x=pt(442),v=pt(y+15),d=pt(4);
          POINT p[3]={{x-d,v+(advancedOpen[tune]?d:-d)},
                      {x,v+(advancedOpen[tune]?-d:d)},
                      {x+d,v+(advancedOpen[tune]?d:-d)}};
          stroke(p,3,DIM,max(1,pt(1)));
        }
        break;
    case PAINT: {
        char name[64];
        paletteLabel(tune, name, sizeof name);
        segment(156, y, 312, "", 0);
        paintRamp(tune, 169, y + 8, 92, 14);
        centeredText(pt(270), pt(y + 15), textFont, WHITE, name, 0);
        chevron(pt(445), pt(y + 15), pt(4), 0, pt(2), DIM);
        break;
    }
    case GRADIENT:
        paintRamp(MODE_COUNT, 157, y + 5, 307, 20);
        break;
    case SWATCHES:
        choiceGroup(y, 3, (const char *[]){"Low", "Stops", "High"}, -1);
        for (int j = 0; j < 3; j++)
            if (j != 1 || style.useMid)
                pill(pt(166 + 104 * j), pt(y + 8), pt(14), pt(14),
                     j == 0   ? opt.start
                     : j == 1 ? style.mid
                              : opt.end);
        break;
    case MEDIA:
        segment(156, y, 192, *background ? "Replace..." : "Choose...",
                keyboardFocus && idx == focused ? !removeSelected : mediaShown());
        segment(348, y, 120, "Remove", keyboardFocus && idx == focused && removeSelected);
        break;
    case EQUALIZE:
        segment(156, y, 312, "Equal sizes", 0);
        break;
    case SLOTS:
        segment(156, y, 36, "<", 0);
        char number[16];
        sprintf(number, "%d / 12", slot + 1);
        centeredText(pt(220), pt(y + 15), textFont, WHITE, number, TA_CENTER);
        segment(250, y, 36, ">", 0);
        segment(288, y, 90, "Save", 0);
        segment(378, y, 90, "Load", 0);
        break;
    }
}
// Pointer help is transient. It never changes the keyboard selection.

static const char *panelHint(void) {
    int i = hoveredRow >= 0 ? hoveredRow : focused;
    static const char *overview[] = {"Open a meter to tune it. Use the switch to show or hide it.",
                                     "Drag a graph to an edge to dock, or its center to swap.",
                                     "Live adjusts every meter. The playback level stays unchanged.",
                                     "Choose a palette or use Edit to create your own.",
                                     "Choose a monitor and snap position, or use Free to move it.",
                                     "Save a layout and its meter settings in one of twelve slots.",
                                     "Point to a control for help."};
    if (editing >= 0) return "Enter applies; Esc or scrolling cancels the edit.";
#ifdef COMPACT_DESKTOP_FIXTURE
    if(tab==PLACEMENT&&desktopHint&&(deskPending||i<=0))return desktopHint;
#endif
    if(tab==COLORS&&backgroundRecord==E2_OPAQUE)return "Stored background controls are unsupported and kept unchanged.";
    if(dockOpaque&&(tab==METERS||tab==LAYOUT))return "Stored layout is unsupported; layout edits are disabled.";
    if(dockPolicyOpaque&&(tab==METERS||tab==LAYOUT))return "Stored view policy kept. Basic layout editing is available.";
    if (i < 0 || i >= rowCount()) {
        if (tab == METERS) {
            static char status[100];
            const char *state = outputStatus();
            const char *meaning = paused ? "; playback unchanged" :
                                  !strcmp(state, "No signal detected") ? "; playback state unknown" : "";
            snprintf(status, sizeof status, "%s%s. Arrows move; Space toggles; Enter opens.", state, meaning);
            return status;
        }
        if (tab == TUNE) return "Arrow keys move; Enter edits; Esc goes back.";
        return overview[tab];
    }
    static const char *meters[] = {"See which frequencies are loudest, from bass to treble.",
                                   "Follow the left and right channels over time.",
                                   "Read frequency vertically and time from left to right.",
                                   "Centered dots mean mono. Wider patterns mean more stereo.",
                                   "Bars show RMS level. Thin lines mark sample peak levels.",
                                   "See the shape of the signal over a few milliseconds.",
                                   "Average-responding, sine-calibrated needle relative to 0 VU.",
                                   "Inspect a longer slice of the live signal, sample by sample."};
    if (tab == METERS && i < MODE_COUNT) {
        if (meterCount == 1 && showing(i))
            return "Keep one graph visible. Enable another before removing it.";
        return meters[i];
    }
    if (tab == PRESETS && i == 1 && focused == 1) return presetHint;
    Row r = rowAt(i);
    if (!rowEnabled(r)) return disabledReason(r);
    if (r.kind == ADVANCED) return "Show or hide timing and measurement details. Playback unchanged.";
    if (r.kind == MEDIA && keyboardFocus && i == focused)
        return removeSelected ? "Remove the background from this layout. The file stays on disk."
               : *background ? "Enter chooses a file. Press Right to select Remove."
                             : "Press Enter to choose a background picture or video.";
    if (r.kind == STREAM) return "Show two wide waveforms with a slim stereo meter between them.";
    if(r.value==&backgroundDarkness)return "Darken only the background media; graph colors and levels are unchanged.";
    if(r.value==&backgroundOpacity)return locked?"Media blends over theme, not wallpaper; zero hides it.":"Media alpha only. Window opacity is separate.";
    if(r.value==&opt.palette)return "Custom opens saved shared colors. Changes switch shared Spectrogram to Palette.";
    if(r.kind==GRADIENT)return "Actual shared palette; local meter colors are unchanged.";
    if (r.kind == PAINT) {
        if (emberMap(tune)) return "Shared colors switch to Palette map. Choose local Ember to keep Ember colors.";
        return "Choose shared or local colors, or edit this meter's current gradient.";
    }
    if (r.value == &work.sensitivity)
        return "100% is calibrated dB. Higher values change bar travel, not timing.";
    if (r.value == &style.rmsTime)
        return "Shorter windows react faster. Right-click the meter for Fast response.";
    if (r.value == &work.traceMs) {
        static char span[90];
        int hz;
        double ms = effectiveLongMs(&hz);
        if (ms < 0) return "Time shown depends on the audio sample rate.";
        if (ms + .05 < work.traceMs)
            snprintf(span, sizeof span, "Actual %.1f ms (%.1f kHz limit).", ms, hz / 1000.);
        else
            snprintf(span, sizeof span, "Latest %.0f ms at %.1f kHz.", ms, hz / 1000.);
        return span;
    }
    if (r.value == &work.traceChannel) return "Both keeps stereo peaks. Mix averages left and right.";
    if (r.value == &work.traceGain) return "Raise gain to make the trace taller without changing volume.";
    if (r.value == &work.traceFill) return "Fill the space between the trace and the center line.";
    if (r.kind == EQUALIZE) return "Drag dividers to resize. Equalize the visible panes here.";
    if (r.value == &layout.shape) return "Layout presets. Dock at edges; center swaps. Esc cancels.";
    if (r.value == &opt.grid) return "Show reference lines on all graphs that support them.";
    if (r.value == &opt.labels)
        return "Axes on hover. RMS & Peak needs no hover: tall L/R, tall and wide measured dBFS.";
    if (r.value == &style.heatLow || r.value == &opt.low) return "The lowest frequency shown, in hertz.";
    if (r.value == &style.heatHigh || r.value == &opt.high) return "The highest frequency shown, in hertz.";
    if (r.value == &style.scopeChannel) return "Both overlays the channels. Mix combines them into one.";
    if (r.value == &style.waveChannels) return "L / R shows left above the line and right below.";
    if (r.value == &dynamics.averageMs) return "Average recent peaks. Longer windows ignore brief jumps.";
    if (r.value == &dynamics.waveInk)
        return effectivePalette(work.paint[WAVEFORM]) == RAINBOW
            ? "Peak Hz: strongest FFT component; Tone: local brightness. Rainbow emphasizes bass in these two modes."
            : "Peak Hz: strongest FFT component, not always fundamental. Tone: fast local brightness.";
    if (r.value == &style.heatMap)
        return work.paint[SPECTROGRAM].palette ? "Local palette wins. Choose Ember map to clear local colors."
                                             : "Shared color changes select Palette map. Choose local Ember to keep its colors.";
    if (r.value == &dynamics.peakMs) return "Short windows let peak markers release sooner after a hit.";
    if (r.value == &dynamics.reactiveBars) return "Color the entire bar by its channel level as it changes.";
    if (r.value == &dynamics.riseMs) return "Shorter rise means faster movement. 0 ms is immediate.";
    if (r.value == &dynamics.decayDb) return "Higher dB/s falls faster. For more travel, adjust Sensitivity.";
    if (r.kind == MONITOR) return "Move the visualizer to another display.";
    if (r.kind == ANCHOR) {
        POINT cursor;
        GetCursorPos(&cursor);
        ScreenToClient(panel, &cursor);
        int dy = round(cursor.y / panelScale) - rowY(i) + 36;
        if (hoveredRow == i && hoverX >= 156 && hoverX < 468 && dy >= 0 && dy < 108)
            return anchorNames[anchors[dy / 36 * 3 + (hoverX - 156) / 104]];
        return "Free restores your window. Select an edge or corner to snap.";
    }
    if (r.value == &dock.depth) return "Change the thickness of a strip along a screen edge.";
    if (r.value == &style.heatScale)
        return hoverX < 156    ? "Log spaces octaves evenly. Linear spaces Hz. Mel follows pitch."
               : hoverX >= 364 ? "Mel follows perceived pitch, with more room for low tones."
               : hoverX >= 260 ? "Linear gives every 100 Hz the same amount of space."
                               : "Log gives each octave equal space, making bass easier to see.";
    if (r.value == &opt.floor) return "The quietest level visible at the bottom of the plot.";
    if (r.value == &display.live) return "Live adapts all eight meters to the signal level.";
    if (r.value == &style.waveGain && !display.live)
        return display.waveLinear ? "100% keeps the usual trace size. Changes display only."
                                  : "100% adds 0 dB. Raise gain to show quieter sounds.";
    if (r.value == &style.scopeGain && !display.live)
        return "Fixed bends high peaks into headroom without shrinking other samples.";
    if (r.value == &style.scopeGain || r.value == &style.waveGain || r.value == &style.stereoZoom)
        return display.live ? "Switch to Fixed to use this gain. Live adjusts it for you."
                            : "Resize the graph without changing playback volume.";
    static const struct {
        const char *name, *help;
    } hints[] = {{"Theme", "Choose a light or dark background for the app."},
                 {"Palette", "Choose a color scheme. Edit opens the shared custom gradient."},
                 {"Gradient", "Preview the palette. Choose Edit to customize colors."},
                 {"Custom colors", "Edit 2-16 color stops. Shared meters preview together."},
                 {"Grid", "Show reference lines behind the graph."},
                 {"Labels on expand", "Show values on hover."},
                 {"Background", "Choose a picture or video behind the graph."},
#ifdef COMPACT_DESKTOP_FIXTURE
                 {"Placement", desktopUnavailable},
#else
                 {"Placement", "Desktop locks the graph behind your open windows."},
#endif
                 {"Window size", "Apply a preset window size."},
                 {"Width", "Set the window width in pixels."},
                 {"Height", "Set the window height in pixels."},
                 {"Opacity", "Fade the entire window, including the graph."},
                 {"Transparent plot", "Let the desktop show through empty parts of the plot."},
                 {"UI scale", "Resize the controls and text."},
#ifdef COMPACT_DESKTOP_FIXTURE
                 {"Desktop opacity", "Retained setting; unavailable in this build."},
                 {"Protect icons", "Desktop safety has not been verified."},
#else
                 {"Desktop opacity", "Fade the desktop visualization."},
                 {"Protect icons", "Leave space around desktop shortcuts."},
#endif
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
                 {"Peak readout", "Show the strongest frequency and level on hover."},
                 {"History", "Show more or less time in the same width."},
                 {"Amplitude", "Linear follows peaks. dB makes quiet sounds more visible."},
                 {"dB floor", "Hide sounds below this level on the dB scale."},
                 {"Color map", "Use Ember or the palette from Appearance."},
                 {"Column time", "Shorter times move the image faster."},
                 {"Gain", "Brighten quiet details in the spectrogram."},
                 {"Projection", "Fan opens upward. XY plots left against right."},
                 {"Point size", "Larger dots are easier to see from a distance."},
                 {"RMS window", "Longer RMS windows steady the bars; playback is unchanged."},
                 {"Minimum level", "Set the lower displayed level, in dBFS."},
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
#include "settings_surface.h"
static void slide(int x) {
    Row r = dragRow;
    double f = clamp(x - 164, 0, 204) / 204.;
    int unit = gainFactor(r);
    double value = r.logarithmic ? r.min * pow((double)r.max / r.min, f) : r.min + (r.max - r.min) * f;
    setValue(r, unit * round(value / unit));
}
static void openPage(int id, int meter) {
    finishEdit(1);
    drag = -1;
    scrollDrag = -1;
    scrollMemory[pageKey()] = scrollY;
    slideDirection = id >= tab ? 1 : -1;
    entrance = (Motion){0, 1, clockMs(), &entrance};
    focused = hoveredRow = -1;
    removeSelected = 0;
    tab = id;
    tune = meter;
    scrollY = scrollMemory[pageKey()];
    wheelRemainder = 0;
    measureSheet();
    InvalidateRect(panel, NULL, FALSE);
}
static void selectSection(int id) { openPage(id, mode); }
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
    if (tune == LEVELS) {
        int ink = dynamics.waveInk, avg = dynamics.averageMs;
        dynamics = DEFAULT_DYNAMICS;
        dynamics.waveInk = ink;
        dynamics.averageMs = avg;
    }
    if (tune == WAVEFORM) dynamics.waveInk = BY_FREQUENCY;
    resetVisual(&style, tune);
    gradientClear(tune);
    resetGraph = 1;
    refresh();
}
static void scene(int id) {
    display = FIXED_DISPLAY;
    style = automatic;
    dynamics = DEFAULT_DYNAMICS;
    options = standard;
    work = INITIAL_WORKSPACE;
    gradientClearAll();
    opt.meters = 0;
    layout = (Arrangement){0};
    mode=SPECTRUM;
    dropLegacyDock();dockPersist=!dockOpaque;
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
    dropLegacyDock();dockPersist=!dockOpaque;
    appearance();
    refresh();
}
static void scrollPointer(int y) {
    int track = listBottom() - listTop(), thumb = track * track / (track + scrollMax());
    if (track > thumb) scrollTo(MulDiv(y - listTop() - scrollDrag, scrollMax(), track - thumb));
}
static Row primaryMeterRow(int id) {
    static const int index[MODE_COUNT] = {1, 1, 3, 2, 0, 1, 0, 0};
    return meterRows[id][index[id]];
}
#include "menu_style.h"
// Keep native item strings and exact palette bitmaps. Only the visible face
// is owner-drawn, using this application's theme and OS high contrast.
static HBITMAP makeMenuRamp(int meter, Paint paint,int current) {
    double f=menuScale();
    int width = max(30, (int)round(f * 48)), height = max(12, (int)round(f * 14));
    int edge = max(1, (int)round(f)), inside = width - edge * 2;
    BITMAPINFO info = {0};
    info.bmiHeader = (BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
    uint32_t *pixels = NULL;
    HBITMAP bitmap = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    if (!bitmap || !pixels) {
        if (bitmap) DeleteObject(bitmap);
        return NULL;
    }
    for (int x = 0; x < width; x++) {
        uint32_t c = x < edge || x >= width - edge ? pixelValue(rampFrame())
            : pixelValue(current?displayedRamp(meter,(x-edge)/(double)(inside-1)):
                         gradientSwatch(meter, paint, (x - edge) / (double)(inside - 1)));
        for (int y = 0; y < height; y++)
            pixels[y * width + x] = 0xff000000 |
                (y < edge || y >= height - edge ? pixelValue(rampFrame()) : c);
    }
    return bitmap;
}
static HBITMAP menuRamp(int meter,Paint paint){return makeMenuRamp(meter,paint,0);}
static void attachMenuBitmap(HMENU menu,HBITMAP bitmap) {
    if (!bitmap) return;
    MENUITEMINFOA info = {.cbSize = sizeof info, .fMask = MIIM_BITMAP, .hbmpItem = bitmap};
    if (!SetMenuItemInfoA(menu, GetMenuItemCount(menu) - 1, TRUE, &info)) DeleteObject(bitmap);
}
static void attachMenuRamp(HMENU menu,int meter,Paint paint){attachMenuBitmap(menu,menuRamp(meter,paint));}
static void attachCurrentRamp(HMENU menu,int meter){
    Paint p=meter==MODE_COUNT?(Paint){SHARED}:work.paint[meter];
    attachMenuBitmap(menu,makeMenuRamp(meter,p,1));
}
static void releaseMenuRamps(HMENU menu) {
    for (int i = 0; i < GetMenuItemCount(menu); i++) {
        MENUITEMINFOA info = {.cbSize = sizeof info, .fMask = MIIM_BITMAP | MIIM_SUBMENU};
        if (GetMenuItemInfoA(menu, i, TRUE, &info)) {
            if (info.hSubMenu) releaseMenuRamps(info.hSubMenu);
            if (info.hbmpItem) DeleteObject(info.hbmpItem);
        }
    }
}
static void destroyMeterMenu(HMENU menu) {
    releaseNativeStyle(menu);
    releaseMenuRamps(menu);
    DestroyMenu(menu);
}
static HMENU createPaintMenu(int id) {
    HMENU menu = CreatePopupMenu();
    Paint *p = &work.paint[id];
    char shared[48];
    snprintf(shared, sizeof shared, "Use shared (%s)", paintNames[opt.palette + 1]);
    for (int i = 0; i < PAINT_COUNT; i++) {
        if (i == CUSTOM || i == INK) continue;
        if (AppendMenuA(menu, MF_STRING | (p->palette == i && !emberMap(id) ? MF_CHECKED : 0),
                        10 + i, i == SHARED ? shared : paintNames[i])) {
            Paint preview = selectPaint(id, *p, i, 0);
            attachMenuRamp(menu, id, preview);
        }
    }
    // One step straight into the full editor of the current meter ramp.
    AppendMenuA(menu,MF_STRING|(p->palette==CUSTOM?MF_CHECKED:0),31,"&Edit gradient...");
    attachCurrentRamp(menu,id);
    if (id == WAVEFORM) {
        AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
        if (AppendMenuA(menu, MF_STRING, 3, "Rainbow by tone")) attachMenuRamp(menu, id, (Paint){RAINBOW, 1});
        if (AppendMenuA(menu, MF_STRING, 4, "White bass / violet highs")) attachMenuRamp(menu, id, (Paint){FROST});
    }
    styleNativeMenu(menu);
    return menu;
}
static HMENU createVisibilityMenu(void) {
    HMENU menu=CreatePopupMenu();
    static const char *names[MODE_COUNT]={"Spec&trum","&Waveform","Spectro&gram","&Stereo scope",
        "&RMS && Peak","&Oscilloscope","&VU meter","&Long trace"};
    for(int id=0;id<MODE_COUNT;id++){
        int on=showing(id);
        AppendMenuA(menu,MF_STRING|(on?MF_CHECKED:0)|((dockOpaque||(on&&meterCount==1))?MF_GRAYED:0),
                    MENU_METERS+id,names[id]);
    }
    styleNativeMenu(menu);return menu;
}
static HMENU createQuickMenu(int id) {
    if((unsigned)id>=MODE_COUNT)return NULL;
    // Show all eight checkable meters directly, not a second settings page.
    HMENU menu=createVisibilityMenu();
    AppendMenuA(menu,MF_SEPARATOR,0,NULL);
    char label[96],palette[48];paletteLabel(id,palette,sizeof palette);
    snprintf(label,sizeof label,"%s palette: %s",id==LEVELS?"RMS && Peak":modes[id],palette);
    AppendMenuA(menu,MF_POPUP,(UINT_PTR)createPaintMenu(id),label);attachCurrentRamp(menu,id);
    AppendMenuA(menu,MF_STRING,31,"&Edit gradient...");attachCurrentRamp(menu,id);
    AppendMenuA(menu,MF_SEPARATOR,0,NULL);
    AppendMenuA(menu,MF_STRING,MENU_APPEARANCE,"&Appearance...");
    AppendMenuA(menu,MF_STRING,MENU_BACKGROUND,"&Background...");
    AppendMenuA(menu,MF_STRING,MENU_THEME,opt.light?"Use &dark theme":"Use &light theme");
    styleNativeMenu(menu);return menu;
}
static HMENU createMeterMenu(int id) {
    if ((unsigned)id >= MODE_COUNT) return NULL;
    HMENU menu = CreatePopupMenu();
    char title[96], value[48], palette[48];
    snprintf(title, sizeof title, "%s settings...", id == LEVELS ? "RMS && Peak" : modes[id]);
    AppendMenuA(menu, MF_STRING, 1, title);
    Row main = primaryMeterRow(id);
    if (main.kind == CHOICES)
        snprintf(value, sizeof value, "%s", main.names[clamp(*main.value, 0, main.n - 1)]);
    else
        snprintf(value, sizeof value, "%d%s", (int)round(*main.value / (double)gainFactor(main)), main.suffix);
    snprintf(title, sizeof title, "%s: %s...", main.title, value);
    AppendMenuA(menu, MF_STRING, 8, title);
    paletteLabel(id, palette, sizeof palette);
    snprintf(title, sizeof title, "Palette: %s", palette);
    AppendMenuA(menu, MF_POPUP, (UINT_PTR)createPaintMenu(id), title);
    attachCurrentRamp(menu,id);
    AppendMenuA(menu,MF_STRING,31,"&Edit gradient...");
    attachCurrentRamp(menu,id);
    if (id == LEVELS) AppendMenuA(menu, MF_STRING, 5, "Fast response (timing only)");
    AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuA(menu, MF_STRING, 9, "Pane layout / sizes...");
    AppendMenuA(menu, MF_STRING, 6, "Reset all pane sizes");
    if (meterCount > 1 && showing(id)) AppendMenuA(menu, MF_STRING|(dockOpaque?MF_GRAYED:0), 7, "Hide meter");
    AppendMenuA(menu,MF_POPUP,(UINT_PTR)createVisibilityMenu(),"&Meters");
    styleNativeMenu(menu);
    return menu;
}
static void focusSetting(const int *value, int kind) {
    measureSheet();
    for (int i = 0; i < rowCount(); i++) {
        Row row = rowAt(i);
        if ((value && row.value == value) || (!value && row.kind == kind)) {
            focused = i;
            keyboardFocus = 1;
            showItem(i);
            InvalidateRect(panel, NULL, FALSE);
            return;
        }
    }
}
static int applyMeterMenu(int id, int cmd) {
    if ((unsigned)id >= MODE_COUNT) return 0;
    if(cmd>=MENU_METERS&&cmd<MENU_METERS+MODE_COUNT){
        int target=cmd-MENU_METERS;
        if(dockOpaque||(showing(target)&&meterCount==1))return 0;
        int was=showing(target);flipMeter(target);
        if(was==showing(target))return 0;
        if(panel)InvalidateRect(panel,NULL,FALSE);
        return 1;
    }
    if(cmd==MENU_THEME){if(picking)return 0;opt.light=!opt.light;appearance();changed();if(panel)InvalidateRect(panel,NULL,FALSE);return 1;}
    if(cmd==7&&(dockOpaque||meterCount<=1||!showing(id)))return 0;
    if (picking && ((cmd >= 10 && cmd < 10 + INK) || cmd == 3 || cmd == 4)) return 0;
    if (cmd >= 10 && cmd < 10 + INK) gradientSelect(id, cmd - 10, 0);
    else if ((cmd == 3 || cmd == 4) && id == WAVEFORM) {
        gradientSelect(id, cmd == 3 ? RAINBOW : FROST, 1);
        dynamics.waveInk = cmd == 3 ? BY_BRIGHTNESS : BY_FREQUENCY;
    } else if (cmd == 5 && id == LEVELS) fastLevelResponse();
    else if (cmd == 6) equalize();
    else if (cmd == 7) flipMeter(id);
    else return 0;
    if (id == SPECTROGRAM && cmd >= 10) style.heatMap = 1;
    changed();
    if (panel) InvalidateRect(panel, NULL, FALSE);
    return 1;
}
static int menuOpenDepth;
static void meterMenuAt(int id,HWND owner,POINT at,int type) {
    if((unsigned)id>=MODE_COUNT||!owner||menuOpenDepth||popupGestureActive())return;
    UINT dd=GetDpiForWindow(owner);activeMenuScale=dd?dd/96.:dpi;
    MONITORINFO mi={sizeof mi};
    activeMenuLimit=GetMonitorInfoW(MonitorFromPoint(at,MONITOR_DEFAULTTONEAREST),&mi)?
                    mi.rcWork.right-mi.rcWork.left:0;
    HMENU menu=type==2?createPaintMenu(id):type==1?createQuickMenu(id):createMeterMenu(id);
    activeMenuScale=0;activeMenuLimit=0;
    if(!menu)return;
    HWND prior=GetFocus();int priorKey=mainKeyFocus;
    ++menuOpenDepth;
    if(flowRecords)flowEvent("menu_show",(ULONG_PTR)owner,(ULONG_PTR)menu,id,type);
    int cmd=modalPopup(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_WORKAREA,at.x,at.y,0,owner,NULL);
    --menuOpenDepth;
    destroyMeterMenu(menu);
    if(owner==window&&GetForegroundWindow()==owner)mainKeyFocus=priorKey;
    if(!cmd){
        // The native loop restores focus. Do not steal focus from another
        // application when the user dismisses a popup by clicking outside.
        if(GetForegroundWindow()==owner&&prior&&IsWindow(prior))SetFocus(prior);
        repaint=1;
        return;
    }
    if(cmd==1||cmd==8||cmd==9||cmd==MENU_APPEARANCE||cmd==MENU_BACKGROUND||(cmd>=30&&cmd<=32)){
        if(!panel||!IsWindowVisible(panel))openPanel();
        if(!panel)return;
        SetForegroundWindow(panel);
        if(picking)return;
        if(cmd==MENU_APPEARANCE||cmd==MENU_BACKGROUND){
            openPage(COLORS,id);
            if(cmd==MENU_BACKGROUND)focusSetting(NULL,MEDIA);
        } else if(cmd==9){
            openPage(LAYOUT,id);focusSetting(NULL,EQUALIZE);
        } else {
            openPage(TUNE,id);
            if(cmd==8)focusSetting(primaryMeterRow(id).value,VALUE);
            if(cmd>=30&&cmd<=32)pickerBegin(id,cmd-30);
        }
        return;
    }
    applyMeterMenu(id,cmd);
    repaint=1;
}
static void meterMenu(int id,HWND owner) {
    POINT at;GetCursorPos(&at);
    if(owner==panel&&keyboardFocus){
        at=(POINT){pt(RAIL+260),pt(rowY(max(0,focused))+15)};
        ClientToScreen(panel,&at);
    }
    meterMenuAt(id,owner,at,owner==panel?2:0);
}
static int scrollbarAt(int x, int y) {
    return !picking && x >= 470 && y >= listTop() && y < listBottom() && scrollMax();
}
static void panelClick(int x, int y) {
    measureSheet();
    // Decide before moving focus: the numeric edit's WM_KILLFOCUS otherwise
    // commits its draft even when the click only starts scrolling.
    finishEdit(!scrollbarAt(x, y));
    SetFocus(panel);
    measureSheet();
    if (x < 0) {
        int id = railAt(x, y);
        if (id >= 0) {
            if (picking) pickerClose(0);
            selectSection(id);
        }
        return;
    }
    if (picking) {
        pickerClick(x, y - pickerOffset() + pickerScroll);
        return;
    }
    if (scrollbarAt(x, y)) {
        int track = listBottom() - listTop(), thumb = track * track / (track + scrollMax());
        int delta = y - listTop() - scrollY * (track - thumb) / scrollMax();
        scrollDrag = delta >= 0 && delta < thumb ? delta : thumb / 2;
        SetCapture(panel);
        scrollPointer(y);
        return;
    }
    if (y < listTop()) {
        if (tab == TUNE) {
            if (x < 50) {
                int previous = tune;
                selectSection(METERS);
                focused = previous;
                showItem(previous);
            } else if (x >= 363)
                openPage(TUNE, (tune + MODE_COUNT + (x < 416 ? -1 : 1)) % MODE_COUNT);
        }
        return;
    }
    if (y >= listBottom() + 42 && y <= listBottom() + 72) {
        if (x >= 363 && x < 468) SendMessageW(panel, WM_CLOSE, 0, 0);
        if (x >= 18 && x <= 126) {
            if (tab == DISPLAY) {
                Display reset = FIXED_DISPLAY;
                dynamics.averageMs = DEFAULT_DYNAMICS.averageMs;
                reset.live = display.live;
                reset.colorTrim = display.colorTrim;
                reset.waveLinear = display.waveLinear;
                reset.waveFloor = display.waveFloor;
                display = reset;
                measureSheet();

                refresh();
                return;
            }
            if (tab == TUNE) {
                resetMeter();
                return;
            }
            if (modalMessageBox(panel,
                            L"Reset visuals, remove the background and unlock the desktop? Presets and "
                            L"sign-in are kept.",
                            L"Reset Compact", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
                return;
            loadMedia(L"");
            if(backgroundRecord!=E2_OPAQUE)setBackgroundValues(e2_defaults(),1);
            setLock(0);
            releaseDock();
            dock.depth = 180;
            mode = SCOPE;
            layout = (Arrangement){0};
            dropLegacyDock();dockPersist=!dockOpaque;
            work = INITIAL_WORKSPACE;
            gradientClearAll();
            opt = defaults;
            display = FIXED_DISPLAY;
            options = studio;
            style = automatic;
            dynamics = DEFAULT_DYNAMICS;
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
            openPage(TUNE, i);
        }
        return;
    }
    Row r = rowAt(i);
    if (!rowEnabled(r)) {
        focused = i;
        InvalidateRect(panel, NULL, FALSE);
        return;
    }
    if (r.kind == ADVANCED) {
        advancedOpen[tune] = !advancedOpen[tune];
        focused = i;
        measureSheet();
        showItem(i);
        InvalidateRect(panel, NULL, FALSE);
        return;
    }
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
    if (r.kind == STREAM) {
        mode = WAVEFORM;
        options = standard;
        options.extra[0] = LEVELS + 1;
        options.extra[1] = LONG_TRACE + 1;
        opt.meters = 1;
        layout = (Arrangement){.shape = ACROSS, .horizontal = {477, 523}};
        dropLegacyDock();dockPersist=!dockOpaque;
        work.tail[0] = work.tail[1] = 0;
        gradientClear(WAVEFORM);
        gradientClear(LONG_TRACE);
        gradientSelect(WAVEFORM, RAINBOW, 1);
        gradientSelect(LONG_TRACE, MONO, 1);
        work.traceMs = 150;
        work.traceGain = 100;
        work.traceChannel = 0;
        work.traceFill = 1;
        style.waveChannels = 0;
        style.waveMs = 2000;
        dynamics.waveInk = BY_BRIGHTNESS;
        style.rmsTime = 35;
        dynamics.peakMs = 10;
        selectMeters();
        resetGraph = 1;
        refresh();
        return;
    }
    if (r.kind == PAINT) {
        meterMenu(tune, panel);
        return;
    }
    if (r.kind == MONITOR) {
        monitorMenu();
        return;
    }
    if (r.kind == ANCHOR) {
        int line = y - rowY(i) + 36;
        if (x >= 156 && line >= 0 && line < 108 && line % 36 < 31) {
            snapTo(anchors[line / 36 * 3 + (x - 156) / 104], -1);
            measureSheet();
        }
        return;
    }
    if (x < (r.n == 7 ? 101 : 156)) return;
    focused = i;
    int k = (x - 156) / 104;
    switch (r.kind) {
    case VALUE:
        if (x >= 382) {
            showItem(i);
            editing = i;
            editRow = r;
            char number[24];
            sprintf(number, "%d", (int)round(*r.value / (double)gainFactor(r)));
            SetWindowTextA(input, number);
            SetWindowPos(input, HWND_TOP, pt(RAIL + 382), pt(rowY(i)), pt(84), pt(30), SWP_SHOWWINDOW);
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
        int j = (x - start) * r.n / ((468) - start);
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
        measureSheet();
        scrollTo(0);
#ifdef COMPACT_DESKTOP_FIXTURE
        return; // unavailable mode selection is not a settings transaction
#else
        break;
#endif
    case SCENE:
        scene((x - 156) / 78);
        break;
    case EQUALIZE:
        equalize();
        break;
    case SLOTS:
        presetHint = presetHelp;
        if (x < 288)
            slot = (slot + (x < 222 ? 11 : 1)) % 12;
        else
            preset(x < 378);
        break;
    }
    refresh();
}
static void panelKey(int key) {
    measureSheet();
    if (key != VK_RIGHT && key != VK_RETURN && key != VK_SPACE) removeSelected = 0;
    int count = rowCount();
    if (key == VK_HOME || key == VK_END || key == VK_PRIOR || key == VK_NEXT) {
        int step = max(1, (listBottom() - listTop()) / 60);
        focused = key == VK_HOME  ? 0
                  : key == VK_END ? count - 1
                                  : clamp(max(focused, 0) + (key == VK_NEXT ? step : -step), 0, count - 1);
        showItem(focused);
        if (key == VK_HOME || key == VK_END) scrollTo(key == VK_HOME ? 0 : scrollMax());
        InvalidateRect(panel, NULL, FALSE);
        return;
    }
    if (key == VK_UP || key == VK_DOWN) {
        focused = focused < 0 ? (key == VK_DOWN ? 0 : count - 1)
                              : (focused + count + (key == VK_DOWN ? 1 : -1)) % count;
        showItem(focused);
        InvalidateRect(panel, NULL, FALSE);
        return;
    }
    if (focused < 0 || focused >= count) return;
    showItem(focused);
    int d = key == VK_LEFT ? -1 : key == VK_RIGHT ? 1 : 0;
    if (!d && key != VK_RETURN && key != VK_SPACE) return;
    int i = focused;
    if (tab == METERS && i < MODE_COUNT) {
        if (key == VK_LEFT) return;
        if (key == VK_RETURN || key == VK_RIGHT) {
            openPage(TUNE, i);
        } else {
            flipMeter(i);
            selectMeters();
            resetGraph = 1;
            refresh();
        }
        return;
    }
    Row r = rowAt(i);
    if (!rowEnabled(r)) return;
    if (r.kind == ADVANCED && d) return;
    int x = d < 0 ? 180 : d > 0 ? 430 : 300;
    switch (r.kind) {
    case ANCHOR: {
        int j = 0;
        while (j < 9 && anchors[j] != dock.anchor)
            j++;
        snapTo(anchors[(j + 9 + (d ? d : 1)) % 9], -1);
        measureSheet();
        return;
    }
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
        x = d ? (d < 0 ? 170 : 265) : key == VK_SPACE ? 305 : 410;
        break;
    case TOGGLE:
    case LOGIN:
        if (d && (d > 0) == !!(r.kind == LOGIN ? startsAtLogin : *r.value)) return;
        break;
    case PLACE:
        if (!d) x = locked ? 185 : 410;
        break;
    case MEDIA:
        if (d) {
            removeSelected = d > 0 && *background;
            InvalidateRect(panel, NULL, FALSE);
            return;
        }
        if (removeSelected) x = 410;
        removeSelected = 0;
        break;
    case STREAM:
    case EQUALIZE:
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
    panelScale =
        fmin(target / 96., fmin((a.right - a.left - dx) / (double)PANEL_W, (a.bottom - a.top - dy) / 366.));
    panelHeight = min(610, (int)floor((a.bottom - a.top - dy) / panelScale));
    pickerScroll = 0;
    if (heading) DeleteObject(heading);
    if (smallFont) DeleteObject(smallFont);
    heading = CreateFontA(-pt(42), 0, 0, 0, 600, 0, 0, 0, 0, 0, 0, 4, 0, "Segoe UI");
    smallFont = CreateFontA(-pt(26), 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 4, 0, "Segoe UI");
    HFONT old = textFont, previous = fieldFont;
    textFont = CreateFontA(-pt(28), 0, 0, 0, 500, 0, 0, 0, 0, 0, 0, 4, 0, "Segoe UI");
    fieldFont = CreateFontA(-pt(14), 0, 0, 0, 500, 0, 0, 0, 0, 0, 0, 4, 0, "Segoe UI");
    SendMessageW(input, WM_SETFONT, (WPARAM)fieldFont, 0);
    if (old) DeleteObject(old);
    if (previous) DeleteObject(previous);
    int w = pt(PANEL_W) + dx, height = pt(panelHeight) + dy;
    SetWindowPos(h, NULL, clamp(anchor.left, a.left, a.right - w),
                 clamp(anchor.top, a.top, a.bottom - height), w, height, SWP_NOACTIVATE | SWP_NOZORDER);
}
static LRESULT CALLBACK panelProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (flowRecords && (m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_MOUSEWHEEL ||
                        m == WM_NCLBUTTONDOWN || m == WM_CAPTURECHANGED ||
                        (m == WM_MOUSEMOVE && (panelMoving || drag >= 0 || scrollDrag >= 0))))
        FLOW("settings_input", m, wp);
    if (moveEvent(h, m, wp, lp)) return 0;
    switch (m) {
    case WM_MEASUREITEM: if(routeMenuMeasure(h,(MEASUREITEMSTRUCT*)lp))return TRUE;break;
    case WM_DRAWITEM: if(routeMenuDraw(h,(DRAWITEMSTRUCT*)lp))return TRUE;break;
    case WM_MENUCHAR: if(menuSkin((HMENU)lp))return nativeMenuChar((HMENU)lp,LOWORD(wp));break;
    case WM_CONTEXTMENU:
        if(popupGestureActive())return 0;
        if(!picking&&tab==TUNE){
            POINT at={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            if(at.x==-1&&at.y==-1){at=(POINT){pt(RAIL+260),pt(rowY(max(0,focused))+15)};ClientToScreen(h,&at);}
            meterMenuAt(tune,h,at,2);return 0;
        }
        break;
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
#ifdef COMPACT_DESKTOP_FIXTURE
        if (!locked&&!deskMainHidden) SetFocus(window);
#else
        if (!locked) SetFocus(window);
#endif
        return 0;
    case WM_LBUTTONDOWN:
        removeSelected = 0;
        keyboardFocus = 0;
        panelClick(((int)round(GET_X_LPARAM(lp) / panelScale) - RAIL), round(GET_Y_LPARAM(lp) / panelScale));
        return 0;
    case WM_MOUSEWHEEL: {
        if (drag >= 0 || scrollDrag >= 0 || picker.drag) return 0;
        if (editing >= 0) {
            finishEdit(0);
            SetFocus(panel);
        }
        measureSheet();
        focused = -1;
        keyboardFocus = 0;
        wheelRemainder += GET_WHEEL_DELTA_WPARAM(wp) * 84. / WHEEL_DELTA;
        int delta = (int)wheelRemainder;
        wheelRemainder -= delta;
        if (picking) {
            pickerScroll = clamp(pickerScroll - delta, 0, max(0, 505 - panelHeight));
            InvalidateRect(panel, NULL, FALSE);
            return 0;
        }
        scrollTo(scrollY - delta);
        POINT pos = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &pos);
        hoverX = round(pos.x / panelScale) - RAIL;
        hoveredRow = hintAt(hoverX, round(pos.y / panelScale));
        return 0;
    }
    case WM_MOUSELEAVE:
        railHover = -1;
        hoveredRow = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (scrollDrag >= 0) {
            scrollPointer(round(GET_Y_LPARAM(lp) / panelScale));
            return 0;
        }
        if (picking) {
            pickerMove(((int)round(GET_X_LPARAM(lp) / panelScale) - RAIL),
                       round(GET_Y_LPARAM(lp) / panelScale) - pickerOffset() + pickerScroll);
            return 0;
        }
        if (drag >= 0)
            slide(((int)round(GET_X_LPARAM(lp) / panelScale) - RAIL));
        else {
            int next = hintAt(((int)round(GET_X_LPARAM(lp) / panelScale) - RAIL),
                              round(GET_Y_LPARAM(lp) / panelScale));
            int rail = railAt((int)round(GET_X_LPARAM(lp) / panelScale) - RAIL,
                              round(GET_Y_LPARAM(lp) / panelScale));
            if (rail != railHover) {
                railHover = rail;
                TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE, h, 0};
                TrackMouseEvent(&track);
                InvalidateRect(h, NULL, FALSE);
            }
            int oldX = hoverX;
            hoverX = ((int)round(GET_X_LPARAM(lp) / panelScale) - RAIL);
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
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        scrollDrag = -1;
        if (picking) pickerCancelDrag();
        drag = -1;
        return 0;
    case WM_KEYDOWN:
        if((wp==VK_APPS||(wp==VK_F10&&GetKeyState(VK_SHIFT)<0))&&popupGestureActive())return 0;
        keyboardFocus = 1;
        hoveredRow = -1;
        if (picking) {
            if (wp == VK_NEXT || wp == VK_PRIOR) {
                pickerScroll = wp == VK_NEXT ? max(0, 505 - panelHeight) : 0;
                InvalidateRect(panel, NULL, FALSE);
                return 0;
            }
            pickerKey((int)wp);
            return 0;
        }
        if(tab==TUNE&&(wp==VK_APPS||(wp==VK_F10&&GetKeyState(VK_SHIFT)<0))){
            SendMessageW(h,WM_CONTEXTMENU,(WPARAM)h,MAKELPARAM(-1,-1));return 0;
        }
        if (wp >= '1' && wp < '1' + MODE_COUNT) {
            if (tab == TUNE) openPage(TUNE, wp - '1');
            shortcutMode(wp - '1');
            return 0;
        }
        if (tab >= TUNE && (wp == VK_BACK || wp == VK_ESCAPE || wp == VK_TAB)) {
            int previous = tune;
            selectSection(METERS);
            focused = previous;
            showItem(previous);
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
    return modalDefaultProc(h, m, wp, lp);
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
        RECT a = {0, 0, pt(PANEL_W), pt(panelHeight)};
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
#ifdef COMPACT_DESKTOP_FIXTURE
    selectSection(deskMainHidden&&!locked?PLACEMENT:METERS);
#else
    selectSection(METERS);
#endif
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
