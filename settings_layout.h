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
static void measureSheet(void) {
    int top = listTop() + 4;
    sheet.count = 0;
    Row *rows = rowsFor(tab, locked);
    for (int i = 0; i < 16; i++) {
        Row r = {0};
        if (tab == METERS) {
            if (i >= MODE_COUNT) break;
            r.title = modes[i];
        } else {
            r = rows[i];
            if (!r.title) {
                if (tab == TUNE)
                    sheet.items[sheet.count++] = (PanelItem){{.title = "Palette", .kind = PAINT}, top, 56};
                if (tab == TUNE) top += 56;
                break;
            }
            if (r.value == &display.waveFloor && display.waveLinear) continue;
            if (tab == DISPLAY && !display.live && r.value != &display.live) continue;
            if (r.kind == DEPTH) {
                if (dock.anchor != TOP_EDGE && dock.anchor != LEFT_EDGE && dock.anchor != RIGHT_EDGE &&
                    dock.anchor != BOTTOM_EDGE)
                    continue;
                r = (Row){"Strip size", &dock.depth, minStrip(dock.anchor), 900, 0, " px"};
            }
            if (display.live &&
                (r.value == &style.scopeGain || r.value == &style.waveGain || r.value == &style.stereoZoom))
                continue;
            if (dock.anchor && (r.kind == SIZES || r.value == &opt.width || r.value == &opt.height)) continue;
        }
        int h = tab == METERS ? 62 : r.kind == ANCHOR ? 124 : 56;
        sheet.items[sheet.count++] = (PanelItem){r, top, h};
        top += h;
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
