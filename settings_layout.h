// Logical panel geometry. One row model for painting, scrolling, focus and hit testing.
enum { RAIL = 166, BODY = 486, PANEL_W = RAIL + BODY, HEADER = 70, FOOTER = 88 };
static const char *tabs[] = {"Meters", "Layout", "Scale", "Appearance", "Placement", "Presets"};
static int panelHeight = 570, scrollDrag = -1, scrollY, scrollMemory[TAB_COUNT + MODE_COUNT];
static int railHover = -1;
static double wheelRemainder;
static int listTop(void) { return HEADER; }
static int listBottom(void) { return panelHeight - FOOTER; }
static int railY(int i) { return 77 + 44 * i; }
static int railAt(int x, int y) {
    if (x < -RAIL + 8 || x >= -8) return -1;
    for (int i = 0; i < TAB_COUNT; i++)
        if (abs(y - railY(i)) < 20) return i;
    return -1;
}
typedef struct {
    Row row;
    int y, height;
} PanelItem;
typedef struct {
    PanelItem items[16];
    int count, end;
} Sheet;
static Sheet sheet;
static int advancedOpen[MODE_COUNT]; // Session-only; stored settings are unchanged.
static int advancedRow(Row r) {
    return r.value == &options.smooth || r.value == &opt.release ||
           r.value == &style.rmsTime || r.value == &dynamics.peakMs ||
           r.value == &dynamics.riseMs || r.value == &dynamics.decayDb ||
           r.value == &style.vuTime;
}
static int edgeDock(void) {
    return dock.anchor == TOP_EDGE || dock.anchor == BOTTOM_EDGE ||
           dock.anchor == LEFT_EDGE || dock.anchor == RIGHT_EDGE;
}
// A disabled row remains in the same place and cannot mutate via any input path.
static int backgroundRow(Row r){return r.value==&backgroundDarkness||r.value==&backgroundOpacity;}
static int rowEnabled(Row r) {
    if(backgroundRow(r))return mediaShown()&&backgroundRecord!=E2_OPAQUE;
    if (r.value == &dock.depth) return !locked && edgeDock();
    if (r.kind == SIZES || r.value == &opt.width || r.value == &opt.height) return !locked && !dock.anchor;
    return 1;
}
static const char *disabledReason(Row r) {
    if(backgroundRow(r))return backgroundRecord==E2_OPAQUE?"Stored data kept":opt.clear&&(media.image||media.pixels)?"Media hidden":"Choose background";
    return r.value == &dock.depth ? "Edge snaps only" : "Free to resize";
}
static int visiblePanelRow(Row r) {
    if (r.value == &display.waveFloor && display.waveLinear) return 0;
    if (tab == DISPLAY && !display.live && r.value != &display.live) return 0;
    if (display.live &&
        (r.value == &style.scopeGain || r.value == &style.waveGain || r.value == &style.stereoZoom)) return 0;
    return 1;
}
static void sheetAdd(Row r, int *top, int h) {
    if (sheet.count >= (int)(sizeof sheet.items / sizeof *sheet.items)) return;
    sheet.items[sheet.count++] = (PanelItem){r, *top, h};
    *top += h;
}
static void measureSheet(void) {
    int top = listTop() + 4, advanced = 0;
    sheet.count = 0;
    Row *rows = rowsFor(tab, locked);
    if (tab == METERS) {
        for (int i = 0; i < MODE_COUNT; i++) sheetAdd((Row){.title = modes[i]}, &top, 62);
    } else {
        for (int i = 0; i < 16 && rows[i].title; i++) {
            Row r = rows[i];
            if (!visiblePanelRow(r)) continue;
            if (tab == TUNE && advancedRow(r)) {
                advanced = 1;
                continue;
            }
            if (r.kind == DEPTH) r = (Row){"Strip size", &dock.depth, minStrip(dock.anchor), 900, 0, " px"};
            sheetAdd(r, &top, r.kind == ANCHOR ? 124 : 56);
        }
        if (tab == TUNE) {
            sheetAdd((Row){.title = "Palette", .kind = PAINT}, &top, 56);
            if (advanced) {
                sheetAdd((Row){.title = "Advanced", .kind = ADVANCED}, &top, 56);
                if (advancedOpen[tune])
                    for (int i = 0; i < 15 && rows[i].title; i++)
                        if (visiblePanelRow(rows[i]) && advancedRow(rows[i])) sheetAdd(rows[i], &top, 56);
            }
        }
    }
    sheet.end = top + 6;
    scrollY = max(0, min(scrollY, sheet.end - listBottom()));
}
static int rowCount(void) { return sheet.count; }
static int rawY(int i) {
    PanelItem a = sheet.items[i];
    return a.y + (a.height - 30) / 2;
}
static int rowY(int i) { return rawY(i) - scrollY; }
static int scrollMax(void) { return max(0, sheet.end - listBottom()); }
static void scrollTo(int y) {
    scrollY = max(0, min(y, scrollMax()));
    InvalidateRect(panel, NULL, FALSE);
}
static int hintAt(int x, int y) {
    if (y < listTop() || y >= listBottom() || x < 10 || x >= 470) return -1;
    for (int i = 0; i < sheet.count; i++) {
        PanelItem a = sheet.items[i];
        if (y + scrollY >= a.y && y + scrollY < a.y + a.height) return i;
    }
    return -1;
}
static void showItem(int i) {
    if (i < 0 || i >= sheet.count) return;
    PanelItem a = sheet.items[i];
    if (a.y - scrollY < listTop())
        scrollTo(a.y - listTop());
    else if (a.y + a.height - scrollY > listBottom())
        scrollTo(a.y + a.height - listBottom());
}
static int pageKey(void) { return tab == TUNE ? TAB_COUNT + tune : tab; }
static int pickerOffset(void) { return max(0, (panelHeight - 505) / 2); }
static int pickerScroll;
