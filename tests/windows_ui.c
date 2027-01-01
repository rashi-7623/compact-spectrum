// Manual desktop smoke test. The settings panel opens briefly against an isolated test window.
#define COMPACT_UI_TEST
#include "../windows.c"
#include <assert.h>
static void initPanel(void) {
    QueryPerformanceFrequency(&frequency);
    SetProcessDPIAware();
    style = automatic;
    opt = defaults;
    mode = SCOPE;
    options = studio;
    selectMeters();
    fonts();
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"CompactUITest";
    assert(RegisterClassW(&wc));
    window = CreateWindowW(wc.lpszClassName, L"Meter test", WS_OVERLAPPEDWINDOW, 20, 20, 800, 300, NULL, NULL,
                           wc.hInstance, 0);
    assert(window);
    assert(!*ini); // Test windows never load or write the user's settings.
    openPanel();
    animationMode = 2;
    InvalidateRect(panel, NULL, FALSE);
    UpdateWindow(panel);
}
static void wheel(HWND h, int d) { SendMessageW(h, WM_MOUSEWHEEL, MAKEWPARAM(0, d), 0); }
static void clickAt(int x, int y) {
    LPARAM at = MAKELPARAM(pt(RAIL + x), pt(y));
    SendMessageW(panel, WM_LBUTTONDOWN, MK_LBUTTON, at);
    SendMessageW(panel, WM_LBUTTONUP, 0, at);
}
static void go(int page) {
    clickAt(-80, railY(page));
    assert(tab == page);
}
static void keyboardActions(void) {
    go(PRESETS);
    work.rail = 317;
    int previous = mode;
    focused = 2;
    assert(rowAt(focused).kind == STREAM);
    panelKey(VK_LEFT);
    panelKey(VK_RIGHT);
    assert(mode == previous && work.rail == 317);
    go(LAYOUT);
    focused = 1;
    assert(rowAt(focused).kind == EQUALIZE);
    panelKey(VK_LEFT);
    panelKey(VK_RIGHT);
    assert(work.rail == 317);
    panelKey(VK_RETURN);
    assert(work.rail == 0);
    go(METERS);
    focused = mode;
    panelKey(VK_LEFT);
    assert(showing(previous) && mode == previous);
    panelKey(VK_RIGHT);
    assert(tab == TUNE && tune == previous);
    go(COLORS);
    for (focused = 0; focused < rowCount() && rowAt(focused).kind != MEDIA; focused++) {}
    assert(focused < rowCount());
    wcscpy(background, L"test-background.png");
    SendMessageW(panel, WM_KEYDOWN, VK_RIGHT, 0);
    assert(*background && strstr(panelHint(), "Remove"));
    SendMessageW(panel, WM_KEYDOWN, VK_RETURN, 0);
    assert(!*background);
}
int main(void) {
    initPanel();
    assert(dragHeight(600) > px(37));
    assert(dragHeight(px(104)) > px(37));
    assert(action(px(22), px(21), 800) == QUICK_SETTINGS);
    assert(action(px(172), px(21), 800) == 3);
    keyboardActions();
    go(PLACEMENT);
    int y = rowY(2);
    clickAt(310, y + 51);
    assert(dock.anchor == BOTTOM_EDGE);

    RECT r;
    GetWindowRect(window, &r);
    Screens s = screens();
    printf("Displays %d. Bottom %ld %ld %ld %ld\n", s.count, r.left, r.top, r.right, r.bottom);
    for (int i = 0; i < s.count; i++) {
        RECT a = s.info[i].rcWork;
        for (int j = 1; j <= 8; j++) {
            snapTo(j, i);
            GetWindowRect(window, &r);
            RECT expected = snappedBounds(a, j, round(opt.width * dpi), round(opt.height * dpi),
                                          round(max(minStrip(j), dock.depth) * dpi));
            assert(r.left >= a.left && r.top >= a.top && r.right <= a.right && r.bottom <= a.bottom);
            if (j == BOTTOM_EDGE) assert(r.bottom == a.bottom && r.left == a.left && r.right == a.right);
            if (j == RIGHT_EDGE) assert(r.right == a.right && r.top == a.top && r.bottom == a.bottom);
            if (!EqualRect(&r, &expected)) {
                printf("bad display %d anchor %d\n", i, j);
                return 1;
            }
        }
    }
    snapTo(FREE, -1);
    RECT bounds;
    GetWindowRect(window, &bounds);
    arrange(bounds.right - bounds.left, bounds.bottom - bounds.top);
    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(80, 100));
    SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(550, 100));
    SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(550, 100));
    GetWindowRect(window, &r);
    assert(EqualRect(&bounds, &r));
    // Native drags enter the shell move loop, so test its hit targets here.
    assert(SendMessageW(window, WM_NCHITTEST, 0, MAKELPARAM(bounds.left + 300, bounds.top + px(45))) ==
           HTCAPTION);
    assert(SendMessageW(window, WM_NCHITTEST, 0, MAKELPARAM(bounds.right - px(49), bounds.top + px(21))) ==
           HTMAXBUTTON);
    for (int step = 2; step <= 4; step++) {
        scale = step * .5;
        assert(action(px(202), px(21), px(600)) == QUICK_SNAP);
        snapGrid = 1;
        for (int j = 0; j < 9; j++)
            assert(action(px(30 + j % 3 * 44), px(21 + j / 3 * 30), px(600)) == QUICK_ZONE + j);
        snapGrid = 0;
    }
    scale = 1;
    go(PRESETS);
    clickAt(290, rowY(2) + 15);
    assert(meterCount == 3 && meterList[1] == LEVELS && meterList[2] == LONG_TRACE);
    assert(work.paint[WAVEFORM].palette == RAINBOW && dynamics.waveInk == BY_BRIGHTNESS);
    for (int step = 2; step <= 4; step++) {
        scale = step * .5;
        int w = px(1200), h = px(170);
        arrange(w, h);
        int width = panes[1].right - panes[1].left;
        assert(width <= px(60));
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(w / 2, h / 2));
        SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(w / 4, h / 2));
        SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(w / 4, h / 2));
        selectMeters();
        arrange(w, h);
        assert(meterList[0] == LEVELS && abs(panes[0].right - width) <= 2);
        dragSplit = dividerAt((POINT){panes[0].right, h / 2});
        moveDivider((POINT){px(80), h / 2});
        dragSplit = -1;
        arrange(w, h);
        assert(abs(panes[0].right - px(80)) <= 2);
        clickAt(290, rowY(2) + 15);
    }
    scale = 1;
    clickAt(167, rowY(1) + 15);
    assert(slot == 11);
    clickAt(265, rowY(1) + 15);
    assert(slot == 0);
    shortcutMode(LEVELS);
    assert(!showing(LEVELS));
    shortcutMode(LEVELS);
    assert(showing(LEVELS));
    for (int i = 0; i < MODE_COUNT; i++)
        if (!showing(i)) flipMeter(i);
    assert(meterCount == MAX_PANES);
    for (int shape = TILES; shape <= DOWN; shape++) {
        layout.shape = shape;
        arrange(970, 400);
        assert(dividerCount == meterCount - 1);
        for (int i = 0; i < meterCount; i++) {
            RECT a = panes[i];
            assert(paneAt((POINT){(a.left + a.right) / 2, (a.top + a.bottom) / 2}) == i);
        }
    }
    go(DISPLAY);
    clickAt(380, rowY(0) + 15);
    assert(display.live && rowCount() == 5);

    go(METERS);
    clickAt(117, rowY(1) + 15);
    assert(tab == TUNE && tune == WAVEFORM);

    clickAt(20, 30);
    assert(tab == METERS);
    clickAt(115, rowY(4) + 15);
    assert(tune == LEVELS);

    int dynamicRow = -1;
    for (int i = 0; i < rowCount(); i++)
        if (rowAt(i).value == &dynamics.reactiveBars) dynamicRow = i;
    assert(dynamicRow >= 0);
    showItem(dynamicRow);
    int reactive = dynamics.reactiveBars;
    clickAt(420, rowY(dynamicRow) + 15);
    assert(dynamics.reactiveBars != reactive);
    openPage(TUNE, SPECTRUM);
    wheel(panel, -120);
    assert(scrollY > 0);
    int threshold = -1;
    for (int i = 0; i < rowCount(); i++) if (rowAt(i).value == &opt.gate) threshold = i;
    assert(threshold >= 0);
    showItem(threshold);
    clickAt(416, rowY(threshold) + 14);
    assert(editing == threshold);
    int before = scrollY, gate = opt.gate;
    SetWindowTextA(input, "-40");
    wheel(input, -120);
    assert(scrollY > before && editing == -1 && opt.gate == gate);
    showItem(threshold);
    clickAt(416, rowY(threshold) + 14);
    assert(editing == threshold);
    SetWindowTextA(input, "-30");
    clickAt(475, listBottom() - 4);
    assert(editing == -1 && opt.gate == gate);
    panelKey(VK_END);
    assert(scrollY == scrollMax());

    openPage(TUNE, SPECTRUM);
    panelKey(VK_HOME);
    go(COLORS);
    clickAt(380, rowY(0) + 13);
    assert(opt.light);

    clickAt(437, rowY(1) + 13);
    assert(picking);
    pickerClose(0);
    Paint original = work.paint[WAVEFORM];
    int shared = opt.palette;
    unsigned start = opt.start;
    pickerBegin(WAVEFORM, 1);
    assert(gradientDraft.value.stop[picker.index].pos == 500);
    pickerClick(30, 410);
    pickerKey(VK_ESCAPE);
    assert(!picking && !memcmp(&original, &work.paint[WAVEFORM], sizeof original));
    pickerBegin(WAVEFORM, 0);
    pickerClick(30, 410);
    pickerKey(VK_RETURN);
    assert(!picking && work.paint[WAVEFORM].palette == CUSTOM);
    assert(work.paint[WAVEFORM].stops[0] == swatches[0] && work.paint[WAVEFORM].reverse == original.reverse);
    assert(opt.palette == shared && opt.start == start);
    go(PLACEMENT);
    RECT ref = {0, 0, 600, 450};
    fitPanel(panel, 144, ref);
    panelHeight = 390;
    SetWindowPos(panel, NULL, 0, 0, pt(PANEL_W) + 18, pt(panelHeight) + 38,
                 SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE);
    wheel(panel, -480);
    assert(scrollY > 0);
    puts("OK: snap and caption targets, 8 panes, stereo swaps and resize at 1x/1.5x/2x, Stream, slots, Live, "
         "sidebar, wheel, keyboard, picker");
    return 0;
}
