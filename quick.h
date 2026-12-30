// Both floating controls draw over the plot. Neither changes the window bounds.
static Motion reveal;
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
static const int tools[] = {QUICK_FOLD, QUICK_SETTINGS, 2, QUICK_DESKTOP, QUICK_FIT, QUICK_LAYOUT, 3};
static int action(int x, int y, int w) {
    if (locked || y < px(5) || y >= px(37)) return -1;
    if (x >= w - px(64)) return x > w - px(35) ? 0 : 1;
    if (x < px(7) || x >= px(217)) return -1;
    int i = (int)((x / scale - 7) / 30);
    return i >= 0 && i < (int)(sizeof tools / sizeof *tools) && (i < 5 || openness > .86) ? tools[i] : -1;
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

static void drawStrip(int w, int corner) {
    int y = px(21);
    if (corner) {
        for (int i = 0; i < 2; i++) {
            int x = w - px(20 + i * 29);
            quickIcon(x, y + px(1), i, opt.light ? RGB(255, 255, 255) : RGB(0, 0, 0));
            quickIcon(x, y, i, hover == i ? (i ? WHITE : RGB(255, 90, 90)) : DIM);
        }
        return;
    }
    COLORREF bg = opt.light ? RGB(244, 244, 244) : RGB(29, 29, 29);
    pill(px(7), px(6), px(150) + round(px(60) * openness), px(30), bg);
    const char *hints[] = {"Close",
                           "Minimize",
                           pin ? "Unpin" : "Always on top",
                           paused ? "Resume" : "Freeze",
                           "Peaks",
                           "Settings",
                           expanded ? "Collapse" : "More controls",
                           "Desktop mode",
                           "Fit monitor width",
                           layout.shape == TILES    ? "Arrange in a row"
                           : layout.shape == ACROSS ? "Stack vertically"
                                                    : "Arrange in a grid"};
    for (int i = 0; i < 7; i++) {
        int id = tools[i];
        if (i >= 5 && openness < .42) continue;
        int x = px(22 + 30 * min(i, 4)) + round(px(30 * max(0, i - 4)) * openness);
        COLORREF ink = (id == 2 && pin) || (id == 3 && paused) ? GREEN : WHITE;
        if (i >= 5) ink = uiTint(bg, ink, unit((openness - .42) / .58));
        if (hover == id)
            pill(x - px(12), y - px(12), px(24), px(24), opt.light ? RGB(222, 222, 222) : RGB(56, 56, 56));
        if (id == QUICK_FOLD)
            chevron(x, y, openness > .5 ? -px(5) : px(5), 0, px(2), ink);
        else
            quickIcon(x, y, id, ink);
        if (hover == id && (i < 5 || openness > .97)) {
            int left = max(px(7), x - px(64));
            pill(left, px(41), px(128), px(22), bg);
            centeredText(left + px(64), px(52), ui, WHITE, hints[id], TA_CENTER);
        }
    }
}
static void overlay(UiLayer *layer, int w, int h, int corner) {
    int width = px(corner ? 86 : 300), height = px(corner ? 43 : 84);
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
    drawStrip(2 * width, corner);
    scale /= 2;
    ui = regular;
    endLayer(layer, dest, x, y);
}
static void drawDrawer(int w, int h) {
    if (locked) return;
    if (!expanded && !showHandle) return;
    overlay(&barLayer, w, h, 0);
    overlay(&cornerLayer, w, h, 1);
}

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
