static COLORREF railFace(void) { return opt.light ? RGB(235, 235, 235) : RGB(27, 27, 27); }
// All coordinates here are logical units. The window handles physical DPI once.
static void navSymbol(int i, int cy, COLORREF ink) {
    int x = pt(29), y = pt(cy), w = pt(2), d = pt(7);
    if (i == METERS) {
        int heights[] = {7, 16, 10, 5};
        for (int k = 0; k < 4; k++)
            pill(x + pt(k * 4 - 7), y - pt(heights[k]) / 2, w, pt(heights[k]), ink);
    } else if (i == DISPLAY) {
        for (int j = -1; j <= 1; j++) {
            int off = j * pt(6);
            box(x - d, y + off, 2 * d, w, ink);
            pill(x + pt(j ? -5 : 1), y + off - pt(2), pt(6), pt(6), ink);
        }
    } else if (i == COLORS) {
        pill(x - d, y - d, d * 2, d * 2, ink);
        pill(x - d + w, y - d + w, d * 2 - 2 * w, d * 2 - 2 * w, railFace());
        box(x, y - d + pt(1), pt(4), d * 2 - pt(2), ink);
    } else if (i == PRESETS) {
        POINT a[] = {{x - d, y - d}, {x + d, y - d}, {x + d, y + d},
                     {x, y + pt(3)}, {x - d, y + d}, {x - d, y - d}};
        stroke(a, 6, ink, w);
    } else {
        int h = i == LAYOUT ? d : pt(5);
        POINT a[] = {{x - d, y - h}, {x + d, y - h}, {x + d, y + h}, {x - d, y + h}, {x - d, y - h}};
        stroke(a, 5, ink, w);
        if (i == LAYOUT) {
            box(x - pt(1), y - d, w, d * 2, ink);
            box(x - d, y - pt(1), 2 * d, w, ink);
        } else
            box(x - pt(4), y + pt(8), pt(8), w, ink);
    }
}
static void paintRail(void) {
    int page = tab == TUNE ? METERS : tab;
    box(0, 0, pt(RAIL), pt(panelHeight), railFace());
    centeredText(pt(19), pt(30), textFont, WHITE, "Settings", 0);
    double at = glide(&navMotion, &tab, page, panelTime, uiMotion, &panelMoving);
    if (railHover >= 0 && railHover != page)
        pill(pt(10), pt(railY(railHover) - 19), pt(RAIL - 20), pt(38), uiTint(railFace(), WHITE, .05));
    pill(pt(10), pt(railY(0) - 19) + round(pt(44) * at), pt(RAIL - 20), pt(38),
         uiTint(railFace(), WHITE, opt.light ? .09 : .12));
    for (int i = 0; i < TAB_COUNT; i++) {
        COLORREF ink = i == page ? WHITE : uiTint(WHITE, railFace(), .26);
        navSymbol(i, railY(i), ink);
        centeredText(pt(49), pt(railY(i)), textFont, ink, tabs[i], 0);
    }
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
    box(0, 0, 2 * a.right, 2 * a.bottom, BG);
    panelTime = clockMs();
    panelMoving = 0;
    measureSheet();
    paintRail();
    int saved = SaveDC(dc);
    SetViewportOrgEx(dc, pt(RAIL), 0, NULL);
    if (picking) {
        SetViewportOrgEx(dc, pt(RAIL), pt(pickerOffset() - pickerScroll), NULL);
        paintPicker();
    } else {
        COLORREF rule = uiTint(BG, WHITE, .13);
        if (tab == TUNE) {
            chevron(pt(24), pt(34), -pt(6), 0, pt(2), WHITE);
            centeredText(pt(48), pt(34), heading, WHITE, modes[tune], 0);
            chevron(pt(389), pt(34), -pt(5), 0, pt(2), DIM);
            chevron(pt(442), pt(34), pt(5), 0, pt(2), DIM);
        } else
            centeredText(pt(21), pt(34), heading, WHITE, tabs[tab], 0);
        box(pt(20), pt(listTop() - 1), pt(445), 1, rule);
        int clip = SaveDC(dc);
        IntersectClipRect(dc, 0, pt(listTop()), pt(BODY), pt(listBottom()));
        double reveal =
            glide(&entrance, &entrance, 1, panelTime, uiMotion && editing < 0 && drag < 0, &panelMoving);
        SetViewportOrgEx(dc, pt(RAIL) + round(pt(10) * slideDirection * (1 - reveal)), 0, NULL);
        for (int i = 1; i < sheet.count; i++) {
            int x = tab == METERS ? 65 : 20;
            box(pt(x), pt(sheet.items[i].y - scrollY), pt(464 - x), 1, uiTint(BG, WHITE, .085));
        }
        if (tab == METERS)
            paintModes();
        else
            for (int i = 0; i < sheet.count; i++)
                paintRow(rowAt(i), rowY(i), i);
        if (tab == DISPLAY && !display.live) {
            centeredText(pt(20), pt(listTop() + 92), textFont, WHITE, "Fixed gain", 0);
            centeredText(pt(20), pt(listTop() + 118), smallFont, DIM,
                         "Set the gain in Waveform, Stereo scope or Oscilloscope.", 0);
            centeredText(pt(20), pt(listTop() + 140), smallFont, DIM,
                         "Choose Live to follow recent peaks across all meters.", 0);
        }
        if (keyboardFocus && focused >= 0 && focused < sheet.count) {
            PanelItem item = sheet.items[focused];
            int y = item.y - scrollY;
            RECT r = {pt(10), pt(y + 2), pt(470), pt(y + item.height - 2)};
            DrawFocusRect(dc, &r);
        }
        RestoreDC(dc, clip);
        if (scrollMax()) {
            int track = listBottom() - listTop(), thumb = track * track / (track + scrollMax());
            int top = listTop() + scrollY * (track - thumb) / scrollMax();
            pill(pt(476), pt(top), pt(5), pt(thumb), uiTint(BG, WHITE, scrollDrag >= 0 ? .60 : .32));
        }
        int y = listBottom();
        box(pt(18), pt(y), pt(450), 1, rule);
        if (tab == COLORS && *background && (hoveredRow == 4 || (hoveredRow < 0 && focused == 4))) {
            RECT path = {pt(20), pt(y + 11), pt(466), pt(y + 36)};
            SetTextAlign(dc, TA_LEFT);
            SetTextColor(dc, DIM);
            SelectObject(dc, smallFont);
            DrawTextW(dc, background, -1, &path, DT_PATH_ELLIPSIS | DT_SINGLELINE | DT_NOPREFIX);
        } else {
            RECT hint = {pt(20), pt(y + 5), pt(466), pt(y + 39)};
            SetTextAlign(dc, TA_LEFT);
            SetTextColor(dc, uiTint(WHITE, BG, .26));
            SelectObject(dc, smallFont);
            DrawTextA(dc, panelHint(), -1, &hint, DT_WORDBREAK | DT_NOPREFIX);
        }
        segment(18, y + 42, 116,
                tab == TUNE      ? "Reset meter"
                : tab == DISPLAY ? "Reset scale"
                                 : "Reset all",
                0);
        if (saveFailed) centeredText(pt(240), pt(y + 57), textFont, DIM, "Save failed", TA_CENTER);
        segment(363, y + 42, 105, "Done", 1);
    }
    RestoreDC(dc, saved);
    panelScale /= 2;
    endLayer(&panelLayer, out, 0, 0);
    EndPaint(h, &ps);
}
