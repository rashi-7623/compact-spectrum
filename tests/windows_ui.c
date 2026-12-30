// Manual desktop smoke test. The settings panel opens briefly against an isolated test window.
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
    window = CreateWindowW(wc.lpszClassName, L"Meter test", WS_POPUP | WS_THICKFRAME, 20, 20, 800, 300, NULL,
                           NULL, wc.hInstance, 0);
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
int main(void) {
    initPanel();
    assert(dragHeight(600) > px(37));
    assert(dragHeight(px(104)) > px(37));
    assert(action(px(22), px(21), 800) == QUICK_SETTINGS);
    assert(action(px(172), px(21), 800) == 3);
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
    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(300, px(45)));
    SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(320, px(45) + 10));
    SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(300, px(45)));
    GetWindowRect(window, &r);
    assert(r.left == bounds.left + 20 && r.top == bounds.top + 10);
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

    clickAt(420, rowY(4) + 15);
    assert(dynamics.reactiveBars);
    openPage(TUNE, SPECTRUM);
    wheel(panel, -120);
    assert(scrollY > 0);
    clickAt(416, rowY(3) + 14);
    assert(editing == 3);
    int before = scrollY;
    wheel(input, -120);
    assert(scrollY > before && editing == -1);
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
    go(PLACEMENT);
    RECT ref = {0, 0, 600, 450};
    fitPanel(panel, 144, ref);
    panelHeight = 390;
    SetWindowPos(panel, NULL, 0, 0, pt(PANEL_W) + 18, pt(panelHeight) + 38,
                 SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE);
    wheel(panel, -480);
    assert(scrollY > 0);
    puts("OK: snap positions, drag targets, Live, sidebar, editor wheel, keyboard, picker, short viewport");
    return 0;
}