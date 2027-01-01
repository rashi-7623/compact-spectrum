// Work on a draft. Closing the panel never writes a partially edited palette.
static int picking;
static struct {
    COLORREF colors[3], originalColors[3];
    Paint original;
    int meter, index, useMid, drag, typing, selectAll;
    int reverse, initialReverse, originalMid, fixedEmber;
    double hue, saturation, value;
    char hex[7];
} picker;

static const COLORREF swatches[] = {RGB(255, 76, 109),  RGB(255, 144, 62), RGB(255, 218, 68),
                                    RGB(182, 249, 74),  RGB(20, 231, 136), RGB(40, 228, 234),
                                    RGB(63, 139, 255),  RGB(145, 90, 255), RGB(238, 85, 217),
                                    RGB(255, 255, 255), RGB(28, 29, 36)};

static void pickerUpdateHex(void) {
    COLORREF c = picker.colors[picker.index];
    sprintf(picker.hex, "%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
}

static void pickerSelect(int index) {
    picker.index = index;
    if (index == 1) picker.useMid = 1;
    picker.typing = 0;
    toHsv(picker.colors[index], &picker.hue, &picker.saturation, &picker.value);
    pickerUpdateHex();
    InvalidateRect(panel, NULL, FALSE);
}

static void pickerBegin(int meter, int index) {
    picking = 1;
    picker.meter = meter;
    pickerScroll = 0;
    entrance = (Motion){0, 1, clockMs(), &entrance};
    picker.drag = 0;
    if (meter != MODE_COUNT) {
        Paint *p = &work.paint[meter];
        picker.original = *p;
        picker.fixedEmber = meter == SPECTROGRAM && !style.heatMap && p->palette == SHARED;
        picker.reverse = picker.fixedEmber ? 0 : p->reverse;
        int id = picker.fixedEmber ? EMBER : effectivePalette(*p);
        for (int i = 0; i < 3; i++)
            picker.colors[i] = sampleStop(id, i * .5, p);
        picker.useMid = picker.colors[1] != vivid(.5, picker.colors[0], 0, picker.colors[2], 0);
    } else {
        picker.original = (Paint){SHARED};
        picker.fixedEmber = picker.reverse = 0;
        picker.colors[0] = opt.start;
        picker.colors[1] = style.mid;
        picker.colors[2] = opt.end;
        picker.useMid = style.useMid;
    }
    pickerSelect(index);
    memcpy(picker.originalColors, picker.colors, sizeof picker.colors);
    picker.originalMid = picker.useMid;
    picker.initialReverse = picker.reverse;
}
static void pickerOpen(int index) { pickerBegin(MODE_COUNT, index); }

static void pickerRelease(void) {
    picker.drag = 0;
    if (GetCapture() == panel) ReleaseCapture();
}

static int pickerColorsChanged(void) {
    return picker.useMid != picker.originalMid ||
           memcmp(picker.colors, picker.originalColors, sizeof picker.colors);
}
static Paint pickerPaint(void) {
    // Direction-only edits retain the authored stock palette and all its stops.
    // The fixed Ember map has no direction of its own; editing it selects Ember.
    if (!pickerColorsChanged()) {
        Paint draft = picker.original;
        if (picker.fixedEmber) draft.palette = EMBER;
        if (draft.palette == INK) draft.palette = MONO;
        draft.reverse = picker.reverse;
        return draft;
    }
    Paint draft = {CUSTOM, picker.reverse, {picker.colors[0], picker.colors[1], picker.colors[2]}};
    if (!picker.useMid) draft.stops[1] = vivid(.5, draft.stops[0], 0, draft.stops[2], 0);
    return draft;
}
static COLORREF pickerRampColor(double t) {
    if (picker.meter == MODE_COUNT)
        return vivid(rampIndex(t, 0) / 511., picker.colors[0], picker.colors[1], picker.colors[2], picker.useMid);
    Paint draft = pickerPaint();
    return sampleStop(effectivePalette(draft), rampIndex(t, draft.reverse) / 511., &draft);
}
static COLORREF rampFrame(void) {
    return opt.light ? RGB(142, 149, 160) : RGB(96, 104, 116);
}
static void pickerClose(int apply) {
    if (apply && picker.typing && strlen(picker.hex) != 6) return;
    pickerRelease();
    picking = 0;
    slideDirection = -1;
    entrance = (Motion){0, 1, clockMs(), &entrance};
    if (apply && picker.meter != MODE_COUNT &&
        (pickerColorsChanged() || picker.reverse != picker.initialReverse)) {
        work.paint[picker.meter] = pickerPaint();
        if (picker.meter == SPECTROGRAM) style.heatMap = 1;
        resetGraph = 1;
        refresh();
    } else if (apply && picker.meter == MODE_COUNT && pickerColorsChanged()) {
        opt.start = picker.colors[0];
        style.mid = picker.colors[1];
        opt.end = picker.colors[2];
        style.useMid = picker.useMid;
        mapPalette(4);
        resetGraph = 1;
        refresh();
    } else
        InvalidateRect(panel, NULL, FALSE);
}

static void pickerDot(int x, int y, int radius, COLORREF c) {
    pill(pt(x - radius), pt(y - radius), pt(radius * 2), pt(radius * 2), c);
}

// One bitmap transfer per field. Reuse the saturation/value plane while only
// the marker moves. A Windows 32-bit DIB stores BGR bytes, unlike COLORREF.
enum PickerField { PALETTE_RAMP, SV_PLANE, HUE_RAMP };
static void pickerField(int y, int height, enum PickerField field) {
    enum { W = 450, H = 158 };
    int plane = field == SV_PLANE;
    static DWORD pixels[H][W];
    static double previousHue = -1;
    DWORD line[W];
    BITMAPINFO info = {0};
    info.bmiHeader = (BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER), W, plane ? -H : -1, 1, 32, BI_RGB};
    if (!plane || picker.hue != previousHue) {
        for (int x = 0; x < W; x++) {
            double t = (double)x / (W - 1);
            COLORREF c = field == PALETTE_RAMP
                             ? pickerRampColor(t)
                         : plane ? hsv(picker.hue, t, 1)
                                 : hsv(t * 360, 1, 1);
            if (plane) {
                for (int j = 0; j < H; j++) {
                    int f = H - 1 - j;
                    pixels[j][x] = RGB(GetBValue(c) * f / (H - 1), GetGValue(c) * f / (H - 1),
                                       GetRValue(c) * f / (H - 1));
                }
            } else
                line[x] = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
        }
        if (plane) previousHue = picker.hue;
    }
    if (field == PALETTE_RAMP) pill(pt(17), pt(y - 1), pt(452), pt(height + 2), rampFrame());
    int radius = pt(min(24, height));
    HRGN mask = CreateRoundRectRgn(pt(18), pt(y), pt(468) + 1, pt(y + height) + 1, radius, radius);
    int saved = SaveDC(dc);
    if (saved && mask) {
        POINT origin;
        GetViewportOrgEx(dc, &origin);
        OffsetRgn(mask, origin.x, origin.y);
        ExtSelectClipRgn(dc, mask, RGN_AND);
    }
    StretchDIBits(dc, pt(18), pt(y), pt(450), pt(height), 0, 0, W, plane ? H : 1,
                  plane ? &pixels[0][0] : line, &info, DIB_RGB_COLORS, SRCCOPY);
    if (saved) RestoreDC(dc, saved);
    DeleteObject(mask);
}

static void pickerMarker(int x, int y, COLORREF c) {
    pickerDot(x, y, 10, RGB(25, 27, 33));
    pickerDot(x, y, 9, RGB(255, 255, 255));
    pickerDot(x, y, 6, c);
}

static void paintPicker(void) {
    int reversed = picker.meter < MODE_COUNT && picker.reverse;
    const char *stops[] = {reversed ? "Start (right)" : "Start", "Mid", reversed ? "End (left)" : "End"};
    COLORREF selected = picker.colors[picker.index];
    COLORREF surfaceColor = opt.light ? RGB(231, 235, 242) : RGB(38, 40, 49);
    box(0, 0, pt(486), pt(505), BG);
    label(pt(20), pt(20), textFont, WHITE, picker.meter == MODE_COUNT ? "Custom palette" : modes[picker.meter], 0);
    if (picker.meter < MODE_COUNT)
        segment(190, 14, 124, "Reverse", picker.reverse);
    label(pt(405), pt(20), textFont, DIM, "Midpoint", TA_RIGHT);
    switchControl(7, &picker.useMid, picker.useMid, 29);
    pickerField(54, 18, PALETTE_RAMP);
    for (int i = 0; i < 3; i++) {
        int x = 18 + i * 152;
        int disabled = i == 1 && !picker.useMid;
        segment(x, 84, 149, disabled ? "Add mid" : stops[i], picker.index == i);
        if (!disabled) pickerDot(x + 21, 99, 9, picker.colors[i]);
    }
    pickerField(130, 158, SV_PLANE);
    pickerMarker(18 + round(449 * picker.saturation), 130 + round(157 * (1 - picker.value)), selected);
    pickerField(308, 14, HUE_RAMP);
    pickerMarker(18 + round(449 * picker.hue / 360), 315, hsv(picker.hue, 1, 1));

    pickerDot(38, 362, 19, surfaceColor);
    pickerDot(38, 362, 17, selected);
    pill(pt(68), pt(344), pt(140), pt(36), picker.typing ? GREEN : surfaceColor);
    if (picker.typing) pill(pt(70), pt(346), pt(136), pt(32), BG);
    char text[48];
    sprintf(text, "#%s%s", picker.hex, picker.typing && !picker.selectAll ? "|" : "");
    if (picker.typing && picker.selectAll)
        pill(pt(87), pt(350), pt(102), pt(24), opt.light ? RGB(192, 239, 221) : RGB(24, 67, 51));
    centeredText(pt(138), pt(362), textFont, WHITE, text, TA_CENTER);
    sprintf(text, "H %d      S %d%%      V %d%%", (int)round(picker.hue), (int)round(picker.saturation * 100),
            (int)round(picker.value * 100));
    centeredText(pt(465), pt(362), textFont, DIM, text, TA_RIGHT);
    for (int i = 0; i < (int)ARRAYSIZE(swatches); i++) {
        int x = 33 + i * 42;
        pickerDot(x, 410, 16, selected == swatches[i] ? WHITE : surfaceColor);
        pickerDot(x, 410, 14, BG);
        pickerDot(x, 410, 13, swatches[i]);
    }
    box(pt(18), pt(440), pt(450), 1, surfaceColor);
    label(pt(20), pt(464), textFont, DIM,
          picker.typing ? "Enter six hex digits" :
          picker.fixedEmber && picker.reverse ? "Apply uses Ember palette" :
          picker.meter < MODE_COUNT ? "Click hex / R: reverse" : "Click hex to type or paste", 0);
    segment(250, 458, 105, "Cancel", 0);
    segment(363, 458, 108, "Apply", strlen(picker.hex) == 6);
}

static void pickerMove(int x, int y) {
    if (!picker.drag) return;
    double t = clamp(x - 18, 0, 449) / 449.;
    if (picker.drag == 1) {
        picker.saturation = t;
        picker.value = 1 - clamp(y - 130, 0, 157) / 157.;
    } else
        picker.hue = t * 360;
    picker.colors[picker.index] = hsv(picker.hue, picker.saturation, picker.value);
    pickerUpdateHex();
    InvalidateRect(panel, NULL, FALSE);
}

static void pickerClick(int x, int y) {
    if (y >= 458 && y <= 488 && x >= 250 && x < 468) {
        if (x <= 352 || x >= 363) pickerClose(x >= 363);
        return;
    }
    picker.typing = x >= 68 && x < 208 && y >= 344 && y < 380;
    picker.selectAll = 1;
    pickerUpdateHex();
    InvalidateRect(panel, NULL, FALSE);
    if (x < 12 || x >= 474) return;
    if (picker.meter < MODE_COUNT && y >= 14 && y <= 44 && x >= 190 && x < 314) {
        picker.reverse = !picker.reverse;
        InvalidateRect(panel, NULL, FALSE);
    } else if (y >= 12 && y <= 46 && x >= 336) {
        picker.useMid = !picker.useMid;
        pickerSelect(picker.useMid ? 1 : picker.index == 1 ? 0 : picker.index);
    } else if (y >= 84 && y < 114 && x >= 18 && x < 468)
        pickerSelect((x - 18) / 152);
    else if ((y >= 125 && y <= 292) || (y >= 300 && y <= 330)) {
        picker.drag = y < 300 ? 1 : 2;
        SetCapture(panel);
        pickerMove(x, y);
    } else if (y >= 393 && y <= 427) {
        picker.colors[picker.index] = swatches[(x - 12) / 42];
        pickerSelect(picker.index);
    }
}

// Copy only an exact six-digit color, with an optional leading hash.
static void pickerPaste(void) {
    if (!OpenClipboard(panel)) return;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    const WCHAR *p = data ? GlobalLock(data) : NULL;
    if (p) {
        size_t n = GlobalSize(data) / sizeof(WCHAR), start = n && p[0] == '#';
        if (n >= start + 7 && p[start + 6] == 0) {
            char digits[7] = {0};
            int i = 0;
            for (; i < 6; i++) {
                WCHAR ch = p[start + i];
                if (ch > 127 || !ch || !strchr("0123456789abcdefABCDEF", ch)) break;
                digits[i] = (char)ch;
            }
            if (i == 6) strcpy(picker.hex, digits);
        }
        GlobalUnlock(data);
    }
    CloseClipboard();
}

static void pickerKey(int key) {
    if (key == VK_ESCAPE || key == VK_RETURN) {
        pickerClose(key == VK_RETURN);
        return;
    }
    if (key == VK_TAB) {
        int direction = GetKeyState(VK_SHIFT) < 0 ? 2 : 1;
        int next = (picker.index + direction) % 3;
        pickerSelect(next == 1 && !picker.useMid ? (next + direction) % 3 : next);
        return;
    }
    if (!picker.typing) {
        if (key == 'R' && picker.meter < MODE_COUNT) {
            picker.reverse = !picker.reverse;
            InvalidateRect(panel, NULL, FALSE);
        }
        return;
    }
    if (GetKeyState(VK_CONTROL) < 0) {
        if (key == 'V')
            pickerPaste();
        else if (key == 'A') {
            picker.selectAll = 1;
            InvalidateRect(panel, NULL, FALSE);
            return;
        } else
            return;
    } else {
        if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) key += '0' - VK_NUMPAD0;
        size_t n = picker.selectAll ? 0 : strlen(picker.hex);
        if (key == VK_BACK || key == VK_DELETE)
            picker.hex[n ? n - 1 : 0] = 0;
        else if (n < 6 && ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'F'))) {
            picker.hex[n] = (char)key;
            picker.hex[n + 1] = 0;
        } else
            return;
    }
    picker.selectAll = 0;
    if (strlen(picker.hex) == 6) {
        unsigned long rgb = strtoul(picker.hex, NULL, 16);
        picker.colors[picker.index] = RGB(rgb >> 16, rgb >> 8, rgb);
        pickerSelect(picker.index);
        picker.typing = 1;
    }
    InvalidateRect(panel, NULL, FALSE);
}
