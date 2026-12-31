// Snap targets use the shell work area, including monitors left of the primary.
enum { FREE, TOP_LEFT, TOP_EDGE, TOP_RIGHT, LEFT_EDGE, RIGHT_EDGE, BOTTOM_LEFT, BOTTOM_EDGE, BOTTOM_RIGHT };
static const int anchors[] = {TOP_LEFT,   TOP_EDGE,    TOP_RIGHT,   LEFT_EDGE,   FREE,
                              RIGHT_EDGE, BOTTOM_LEFT, BOTTOM_EDGE, BOTTOM_RIGHT};
static const char *anchorNames[] = {"Free",  "Top left",    "Top",    "Top right",   "Left",
                                    "Right", "Bottom left", "Bottom", "Bottom right"};
typedef struct {
    MONITORINFOEXW info[32];
    int count, current;
} Screens;
static BOOL CALLBACK collectScreen(HMONITOR m, HDC dc, LPRECT area, LPARAM data) {
    (void)dc;
    (void)area;
    Screens *s = (Screens *)data;
    MONITORINFOEXW *mi = &s->info[s->count];
    mi->cbSize = sizeof *mi;
    if (GetMonitorInfoW(m, (MONITORINFO *)mi)) {
        if ((*dock.device && !lstrcmpiW(mi->szDevice, dock.device)) ||
            (!*dock.device && MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) == m))
            s->current = s->count;
        s->count++;
    }
    return s->count < 32;
}
static Screens screens(void) {
    Screens s = {.current = -1};
    EnumDisplayMonitors(NULL, NULL, collectScreen, (LPARAM)&s);
    if (s.current < 0) {
        for (int i = 0; i < s.count; i++)
            if (s.info[i].dwFlags & MONITORINFOF_PRIMARY) s.current = i;
        if (s.current < 0) s.current = 0;
    }
    return s;
}
static RECT snappedBounds(RECT a, int where, int width, int height, int depth) {
    int w = a.right - a.left, h = a.bottom - a.top;
    width = min(w, width);
    height = min(h, height);
    if (where == TOP_EDGE || where == BOTTOM_EDGE) {
        width = w;
        height = min(h, depth);
    }
    if (where == LEFT_EDGE || where == RIGHT_EDGE) {
        height = h;
        width = min(w, depth);
    }
    int x = where == RIGHT_EDGE || where == TOP_RIGHT || where == BOTTOM_RIGHT ? a.right - width : a.left;
    int y = where == BOTTOM_LEFT || where == BOTTOM_RIGHT || where == BOTTOM_EDGE ? a.bottom - height : a.top;
    return (RECT){x, y, x + width, y + height};
}
static int minStrip(int where) {
    return where == LEFT_EDGE || where == RIGHT_EDGE ? max(100, (int)ceil(opt.zoom * 2.72))
                                                     : max(80, (int)round(opt.zoom * 1.04));
}
static void snapTo(int where, int index) {
    if (locked || applyingDock || IsIconic(window)) return;
    if (IsZoomed(window)) ShowWindow(window, SW_RESTORE);
    Screens s = screens();
    if (!s.count) return;
    MONITORINFOEXW mi = s.info[index >= 0 && index < s.count ? index : s.current];
    RECT before;
    GetWindowRect(window, &before);
    if (!dock.anchor) dock.floating = before;
    RECT a = mi.rcWork;
    // Win32 can enlarge a programmatic window to its minimum track size.
    // Apply that minimum before aligning the right/bottom edges.
    int w = max(px(265), round(opt.width * dpi)), h = max(px(104), round(opt.height * dpi));
    RECT to = snappedBounds(a, where, w, h, round(max(minStrip(where), dock.depth) * dpi));
    if (where == FREE) {
        int left = max(a.left, min(a.right - w, dock.floating.left));
        int top = max(a.top, min(a.bottom - h, dock.floating.top));
        if (index >= 0) {
            left = max(a.left, (a.left + a.right - w) / 2);
            top = max(a.top, (a.top + a.bottom - h) / 2);
        }
        OffsetRect(&to, left - to.left, top - to.top);
    }
    dock.anchor = where;
    lstrcpynW(dock.device, mi.szDevice, CCHDEVICENAME);
    applyingDock = 1;
    SetWindowPos(window, NULL, to.left, to.top, to.right - to.left, to.bottom - to.top,
                 SWP_NOACTIVATE | SWP_NOZORDER);
    applyingDock = 0;
    changed();
    if (panel) InvalidateRect(panel, NULL, FALSE);
}
static void monitorMenu(void) {
    Screens s = screens();
    HMENU menu = CreatePopupMenu();
    for (int i = 0; i < s.count; i++) {
        RECT r = s.info[i].rcMonitor;
        WCHAR title[96];
        wsprintfW(title, L"Display %d    %ld x %ld%s", i + 1, r.right - r.left, r.bottom - r.top,
                  (s.info[i].dwFlags & MONITORINFOF_PRIMARY) ? L"   (main)" : L"");
        AppendMenuW(menu, MF_STRING | (i == s.current ? MF_CHECKED : 0), i + 1, title);
    }
    POINT point;
    GetCursorPos(&point);
    int id = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, panel, NULL);
    DestroyMenu(menu);
    if (id) snapTo(dock.anchor, id - 1);
}
static void releaseDock(void) {
    dock.anchor = 0;
    *dock.device = 0;
    changed();
}
