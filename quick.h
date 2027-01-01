// A single hover strip leaves every control one click away.
static const int tools[] = {QUICK_SETTINGS, 2, QUICK_DESKTOP, QUICK_FIT, QUICK_LAYOUT, 3, QUICK_SNAP};
static int narrowStrip, splitTools;
static void toolStripGeometry(int w) {
    narrowStrip = w < px(320);
    // In small grids the first vertical boundary must have a real gap in
    // the hover strip. Keep its left edge clear for a first-pane body too.
    splitTools = splitToolbarFor(w);
}
static int toolAt(int i) { return narrowStrip && i == 4 ? QUICK_SNAP : tools[i]; }
static int toolLeft(int i, int w) {
    if (!splitTools) return px(7 + i * 30);
    return i < 4 ? px(15 + i * 28) : w - px(115);
}
static int toolRight(int i, int w) {
    if (!splitTools) return px(37 + i * 30);
    return i < 4 ? px(15 + (i + 1) * 28) : w - px(93);
}
static int toolbarAction(int x,int y,int w) {
    if (y < px(5) || y >= px(37)) return -1;
    if (x >= w - px(93)) return x > w - px(35) ? 0 : x > w - px(64) ? QUICK_MAX : 1;
    toolStripGeometry(w);
    for (int i = 0; i < (narrowStrip ? 5 : 7); i++)
        if (x >= toolLeft(i, w) && x < toolRight(i, w)) return toolAt(i);
    return -1;
}
static int action(int x,int y,int w) {
    if(locked)return -1;
    if(dockChromeCompact&&!keyboardTools)
        return PtInRect(&dockReveal,(POINT){x,y})?QUICK_CONTROLS:-1;
    if(snapGrid&&x>=px(8)&&x<px(140)&&y>=px(6)&&y<px(96)){
        int col=min(2,(x-px(8))*3/px(132)),row=min(2,(y-px(6))*3/px(90));
        return QUICK_ZONE+row*3+col;
    }
    return toolbarAction(x,y,w);
}
// The same miniature monitor represents a target in both windows.
static void zoneIcon(int x, int y, int j, int u, COLORREF ink) {
    int w = u * 3, h = u * 2, line = max(1, u / 3);
    POINT border[] = {{x - w, y - h}, {x + w, y - h}, {x + w, y + h}, {x - w, y + h}, {x - w, y - h}};
    stroke(border, 5, ink, line);
    int col = j % 3, row = j / 3;
    int a = col == 1 && j != 4 ? 4 * u : 2 * u;
    int b = row == 1 && j != 4 ? 2 * u : u;
    box(x + (col - 1) * u - a / 2, y + (row - 1) * u - b / 2, a, b, ink);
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
    if (id == QUICK_SNAP) {
        zoneIcon(x, y, 0, px(3), fg);
        return;
    }
    if (id == QUICK_MAX) {
        int r = px(5), d = IsZoomed(window) ? px(2) : 0;
        if (d) {
            POINT back[] = {{x - r + d, y - r + d},
                            {x - r + d, y - r - d},
                            {x + r + d, y - r - d},
                            {x + r + d, y + r - d},
                            {x + r - d, y + r - d}};
            stroke(back, 5, fg, weight);
        }
        POINT front[] = {{x - r - d, y - r + d},
                         {x + r - d, y - r + d},
                         {x + r - d, y + r + d},
                         {x - r - d, y + r + d},
                         {x - r - d, y - r + d}};
        stroke(front, 5, fg, weight);
        return;
    }
    if (id >= QUICK_DESKTOP) {
        int r = px(7), d = px(5);
        if (id == QUICK_FIT) {
            POINT a[] = {{x - r, y}, {x + r, y}};
            stroke(a, 2, fg, weight);
            chevron(x - d, y, -px(4), 0, weight, fg);
            chevron(x + d, y, px(4), 0, weight, fg);
        } else {
            POINT a[] = {{x - r, y - d}, {x + r, y - d}, {x + r, y + d}, {x - r, y + d}, {x - r, y - d}};
            stroke(a, 5, fg, weight);
            if (id == QUICK_DESKTOP) {
                box(x - px(1), y + d, weight, px(3), fg);
                box(x - px(4), y + px(8), px(8), weight, fg);
            } else {
                if (layout.shape != DOWN) box(x, y - d, weight, d * 2, fg);
                if (layout.shape != ACROSS) box(x - r, y, r * 2, weight, fg);
            }
        }
        return;
    }
    if (id == QUICK_SETTINGS) {
        for (int i = 0; i < 8; i++) {
            double a = i * .785398;
            pill(x + round(px(7) * cos(a)) - px(2), y + round(px(7) * sin(a)) - px(2), px(4), px(4), fg);
        }
        pill(x - px(7), y - px(7), px(14), px(14), fg);
        pill(x - px(4), y - px(4), px(8), px(8), BG);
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

static void drawStrip(int w, int corner) {
    int y = px(21);
    if (corner) {
        pill(w - px(93), px(6), px(87), px(30), BG);
        for (int i = 0; i < 3; i++) {
            int x = w - px(20 + i * 29);
            int id = i == 1 ? QUICK_MAX : i == 2 ? 1 : 0;
            quickIcon(x, y, id, hover == id ? (id ? WHITE : RGB(255, 90, 90)) : DIM);
        }
        return;
    }
    COLORREF bg = opt.light ? RGB(244, 244, 244) : RGB(29, 29, 29);
    if (snapGrid) {
        pill(px(6), px(5), px(136), px(93), bg);
        for (int j = 0; j < 9; j++) {
            int cx = px(30 + 44 * (j % 3)), cy = px(21 + 30 * (j / 3));
            if (hover == QUICK_ZONE + j) pill(cx - px(19), cy - px(13), px(38), px(26), BG);
            if (anchors[j] == FREE)
                centeredText(cx, cy, ui, dock.anchor == FREE ? GREEN : WHITE, "Free", TA_CENTER);
            else
                zoneIcon(cx, cy, j, px(3), dock.anchor == anchors[j] ? GREEN : WHITE);
        }
        if (hover >= QUICK_ZONE) {
            pill(px(146), px(41), px(110), px(24), bg);
            centeredText(px(201), px(53), ui, WHITE, anchorNames[anchors[hover - QUICK_ZONE]], TA_CENTER);
        }
        return;
    }
    if (splitTools) {
        pill(toolLeft(0, w), px(6), toolRight(3, w) - toolLeft(0, w), px(30), bg);
        pill(toolLeft(4, w), px(6), toolRight(4, w) - toolLeft(4, w), px(30), bg);
    } else
        pill(px(7), px(6), px(narrowStrip ? 150 : 210), px(30), bg);
    const char *hints[] = {"Close",
                           "Minimize",
                           pin ? "Unpin" : "Always on top",
                           paused ? "Resume display" : "Freeze display",
                           "Peaks",
                           "Settings",

#ifdef COMPACT_DESKTOP_FIXTURE
                           "Desktop unavailable",
#else
                           "Desktop mode",
#endif
                           "Fit monitor width",
                           layout.shape == TILES    ? "Arrange in a row"
                           : layout.shape == ACROSS ? "Stack vertically"
                                                    : "Arrange in a grid",
                           "Maximize",
                           "Snap to screen"};
    for (int i = 0; i < (narrowStrip ? 5 : 7); i++) {
        int id = toolAt(i);
        int x = splitTools ? (toolLeft(i, w) + toolRight(i, w)) / 2 : px(22 + 30 * i);
#ifdef COMPACT_DESKTOP_FIXTURE
        COLORREF ink = id==QUICK_DESKTOP?DIM:((id == 2 && pin) || (id == 3 && paused) ? GREEN : WHITE);
#else
        COLORREF ink = (id == 2 && pin) || (id == 3 && paused) ? GREEN : WHITE;
#endif
        if (hover == id)
            pill(x - px(12), y - px(12), px(24), px(24), opt.light ? RGB(222, 222, 222) : RGB(56, 56, 56));
        quickIcon(x, y, id, ink);
        if (hover == id) {
            int left = max(px(7), x - px(64));
            pill(left, px(41), px(128), px(22), bg);
            centeredText(left + px(64), px(52), ui, WHITE, hints[id], TA_CENTER);
        }
    }
    // Use the existing transient hint band; never resize the plot.
    if (hover < 0 && (unsigned)hoverMeter < MODE_COUNT) {
        char text[80];
        snprintf(text, sizeof text, "%s | %s", modes[hoverMeter], outputStatus());
        int width = min(w - px(14), px(286));
        if (width > px(60)) {
            pill(px(7), px(41), width, px(22), bg);
            RECT hint = {px(12), px(41), px(2) + width, px(63)};
            SelectObject(dc, ui);
            SetTextAlign(dc, TA_LEFT);
            SetTextColor(dc, WHITE);
            DrawTextA(dc, text, -1, &hint, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }
}
static void overlay(UiLayer *layer, int w, int h, int corner) {
    int width = min(w, px(corner ? 96 : 300)), height = px(corner ? 43 : 100);
    int x = corner ? w - width : 0, y = 0;
    height = min(h, height);
    HDC dest = dc;
    if (!beginLayer(layer, dest, width, height)) {
        drawStrip(w, corner);
        return;
    }
    // Preserve the live graph, wallpaper key and media behind rounded edges.
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchBlt(dc, 0, 0, width * 2, height * 2, dest, x, y, width, height, SRCCOPY);
    HFONT regular = ui;
    scale *= 2;
    ui = barFont;
    drawStrip(2 * (corner ? width : w), corner);
    scale /= 2;
    ui = regular;
    endLayer(layer, dest, x, y);
}
static void drawToolbar(int w, int h) {
    if (locked) return;
    if (!expanded && !showHandle) return;
    if(dockChromeCompact&&!keyboardTools){
        if(pressed)return;
        RECT r=dockReveal,g=dockGrip;
        if(!IsRectEmpty(&r)){
            pill(r.left,r.top,r.right-r.left,r.bottom-r.top,BG);
            centeredText((r.left+r.right)/2,(r.top+r.bottom)/2,axis,WHITE,
                         r.right-r.left>=px(52)?"Controls":"Tab",TA_CENTER);
        }
        if(!IsRectEmpty(&g)){
            int x=(g.left+g.right)/2,y=(g.top+g.bottom)/2;
            pill(g.left,g.top,g.right-g.left,g.bottom-g.top,BG);
            box(x-px(5),y-px(2),px(10),max(1,px(1)),DIM);
            box(x-px(5),y+px(2),px(10),max(1,px(1)),DIM);
        }
        return;
    }
    toolStripGeometry(w);
    overlay(&barLayer, w, h, 0);
    overlay(&cornerLayer, w, h, 1);
}
#ifndef COMPACT_DESKTOP_FIXTURE

// The wallpaper remains click-through. A separate, small, owned control
// only occupies visible desktop space clear of icons and other windows.
static LRESULT CALLBACK deskProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC old = dc;
        dc = BeginPaint(h, &ps);
        box(0, 0, px(102), px(34), BG);
        quickIcon(px(17), px(16), QUICK_DESKTOP, GREEN);
        quickIcon(px(51), px(16), QUICK_SETTINGS, WHITE);
        quickIcon(px(85), px(16), 0, WHITE);
        EndPaint(h, &ps);
        dc = old;
        return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        int x = GET_X_LPARAM(lp);
        if (x < px(34))
            setLock(0);
        else if (x < px(68))
            openPanel();
        else
            PostMessageW(window, WM_CLOSE, 0, 0);
        return 0;
    }
    if (msg == WM_RBUTTONUP) {
        trayMenu();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void updateDeskTools(void) {
    if (!locked) return;
    static ULONGLONG poll;
    ULONGLONG now = GetTickCount64();
    if (now < poll) return;
    poll = now + 60;
    POINT p;
    if (!previous || covered || !GetCursorPos(&p) || !ScreenToClient(window, &p) ||
        !PtInRegion(previous, p.x, p.y)) {
        if (deskTools && IsWindowVisible(deskTools)) ShowWindow(deskTools, SW_HIDE);
        return;
    }
    int width = px(102), height = px(34);
    RECT a;
    if (deskTools && IsWindowVisible(deskTools)) {
        GetWindowRect(deskTools, &a);
        OffsetRect(&a, -monitorRect.left, -monitorRect.top);
        if (PtInRect(&a, p) && PtInRegion(previous, a.left, a.top) &&
            PtInRegion(previous, a.right - 1, a.bottom - 1))
            return;
    }
    int x = px(9), y = px(9), found = 0;
    HRGN mask = CreateRectRgn(0, 0, 0, 0);
    for (; y + height < monitorRect.bottom - monitorRect.top && !found; y += height) {
        for (x = px(9); x + width < monitorRect.right - monitorRect.left; x += px(24)) {
            SetRectRgn(mask, x, y, x + width, y + height);
            if (CombineRgn(mask, mask, previous, RGN_DIFF) == NULLREGION) {
                found = 1;
                break;
            }
        }
    }
    DeleteObject(mask);
    if (!found) {
        if (deskTools) ShowWindow(deskTools, SW_HIDE);
        return;
    }
    if (!deskTools) {
        WNDCLASSW wc = {0};
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpfnWndProc = deskProc;
        wc.hCursor = LoadCursor(NULL, IDC_HAND);
        wc.lpszClassName = L"CompactDesktopActions";
        RegisterClassW(&wc);
        deskTools = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName,
                                    L"Window / Settings / Close", WS_POPUP, 0, 0, width, height, window, NULL,
                                    wc.hInstance, NULL);
    }
    x += monitorRect.left;
    y += monitorRect.top - height;
    if (IsWindowVisible(deskTools) && GetWindowRect(deskTools, &a) && a.left == x && a.top == y &&
        a.right - x == width)
        return;
    SetWindowRgn(deskTools, CreateRoundRectRgn(0, 0, width + 1, height + 1, height, height), FALSE);
    SetWindowPos(deskTools, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(deskTools, NULL, FALSE);
}
#endif
