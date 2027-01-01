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
static int settingRow(const int *value, int kind) {
    for (int i = 0; i < rowCount(); ++i) {
        Row r = rowAt(i);
        if (value ? r.value == value : r.kind == kind) return i;
    }
    assert(!"Required setting row missing");
    return -1;
}
static void clickRow(int i, int x, int dy) {
    assert(i >= 0 && i < rowCount());
    showItem(i);
    int y = rowY(i) + dy;
    assert(hintAt(x, y) == i);
    clickAt(x, y);
}
static void arrangeClient(void) {
    RECT r;
    assert(GetClientRect(window, &r));
    assert(r.right >= px(265) && r.bottom >= px(104));
    arrange(r.right, r.bottom);
    assert(dockGeomValid && dt_same_rect(dockGeom.area, rectToDT(r)));
}
static void resizeTestClient(int w, int h) {
    assert(!dock.anchor);
    MONITORINFO monitor={sizeof monitor};
    assert(GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor));
    // The 2x simulated scale may request more than the physical monitor
    // can hold. Use a real on-screen client size, not an oversized model.
    w=min(w,monitor.rcWork.right-monitor.rcWork.left);
    h=min(h,monitor.rcWork.bottom-monitor.rcWork.top);
    assert(w>=px(265)&&h>=px(104));
    assert(SetWindowPos(window, NULL, 0, 0, w, h, SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER));
    RECT r;
    assert(GetClientRect(window, &r));
    if (r.right != w || r.bottom != h) {
        printf("Client request %dx%d, actual %ldx%ld, scale %.2f\n",w,h,r.right,r.bottom,scale);
        fflush(stdout);
    }
    assert(r.right == w && r.bottom == h);
    arrangeClient();
}
static POINT midPane(int id) {
    DTRect r = dockGeom.pane[id];
    return (POINT){(r.l + r.r) / 2, (r.t + r.b) / 2};
}
static void mouseStep(UINT msg, POINT p) {
    SendMessageW(window, msg, msg == WM_LBUTTONUP ? 0 : MK_LBUTTON, MAKELPARAM(p.x, p.y));
}
static void testSwapAndResize(void) {
    // The visible dock, hit coordinates and the WM gesture must all refer
    // to the same real client size. A virtual arrange() is not sufficient.
    resizeTestClient(px(1200), px(170));
    int width = dt_w(dockGeom.pane[LEVELS]);
    assert(width <= px(60) && width > 0);
    POINT from = midPane(LEVELS), to = midPane(WAVEFORM);
    assert(paneAt(from) >= 0 && meterList[paneAt(from)] == LEVELS && dividerAt(from) < 0);
    assert(paneAt(to) >= 0 && meterList[paneAt(to)] == WAVEFORM && dividerAt(to) < 0);
    assert(!captionAt(from,dockGeom.area.b) && action(from.x,from.y,dockGeom.area.r) < 0);
    DTDrop intent;
    DTPPlan swap;
    DTRect area=dockArea();
    assert(dt_pick_drop(&dockGeom,LEVELS,to.x,to.y,&intent)==DT_OK && intent.zone==DT_ZONE_CENTER);
    assert(dtp_preview_drop(&dockTree,dockPolicy,intent,area,dockScale(),&swap)==DT_OK);
    unsigned active=dockTree.active;
    DTVState before=dockTree;
    mouseStep(WM_LBUTTONDOWN,from);
    mouseStep(WM_MOUSEMOVE,to);
    assert(dragGesture && dragPlanValid && dragZone==DT_ZONE_CENTER && dtv_equal(&dockTree,&before));
    assert(dtv_equal(&dragPlan.tree.next,&swap.tree.next));
    mouseStep(WM_LBUTTONUP,to);
    arrangeClient();
    assert(dockTree.active==active && meterList[0] == LEVELS && meterList[1]==WAVEFORM && meterList[2]==LONG_TRACE);
    assert(dtv_equal(&dockTree,&swap.tree.next) && dtp_same(dockPolicy,swap.nextPolicy));
    assert(!memcmp(dockGeom.pane,swap.geom.pane,sizeof dockGeom.pane));
    // A center swap retains the split topology. The capped RMS plot may
    // occupy a different width in its new slot; measure the actual cap.
    assert(dt_w(dockGeom.plot[LEVELS])==px(128));
    int swappedWidth=dt_w(dockGeom.pane[LEVELS]);
    DTRect levels=dockGeom.pane[LEVELS];
    POINT edge={levels.r,(levels.t+levels.b)/2};
    int which=dividerAt(edge);
    assert(which>=0 && !dockGeom.divider[which].axis);
    POINT target={px(80),edge.y};
    DTPPlan resize;
    assert(dtp_preview_resize(&dockTree,dockPolicy,dockGeom.divider[which].node,target.x,area,dockScale(),&resize)==DT_OK);
    before=dockTree;
    mouseStep(WM_LBUTTONDOWN,edge);
    mouseStep(WM_MOUSEMOVE,target);
    assert(pressed==3 && dragGesture && dragPlanValid && dtv_equal(&dockTree,&before));
    assert(dtv_equal(&dragPlan.tree.next,&resize.tree.next));
    mouseStep(WM_LBUTTONUP,target);
    arrangeClient();
    assert(dtv_equal(&dockTree,&resize.tree.next) && dtp_same(dockPolicy,resize.nextPolicy));
    assert(!memcmp(dockGeom.pane,resize.geom.pane,sizeof dockGeom.pane));
    assert(dockGeom.pane[LEVELS].l==0 && abs(dockGeom.pane[LEVELS].r-px(80))<=2);
    assert(dt_w(dockGeom.plot[LEVELS])<=px(128) && active == dockTree.active);
    printf("Stream %.1fx (%dx%d client): RMS %d -> %d -> %d px, swap/resize preview exact\n",
           scale,area.r,area.b,width,swappedWidth,dt_w(dockGeom.pane[LEVELS]));
    fflush(stdout);
}
static void keyboardActions(void) {
    // Two uncapped panes make Equal sizes visibly nontrivial. The old
    // work.rail field is retained for legacy migration, not current splits.
    int previous = mode;
    options = standard;
    options.extra[0] = WAVEFORM + 1;
    opt.meters = 0;
    layout = (Arrangement){.shape = ACROSS, .horizontal = {317}};
    dropLegacyDock();
    selectMeters();
    arrangeClient();
    dockPolicy.manual = 1u << WAVEFORM;
    dockGeomValid = 0;
    arrangeClient();
    DTVState before = dockTree;
    DTPPolicy beforePolicy = dockPolicy;
    DTLayout beforeGeom = dockGeom;
    assert(meterCount == 2 && meterList[0] == previous && meterList[1] == WAVEFORM);
    assert(dt_w(beforeGeom.pane[previous]) < dt_w(beforeGeom.pane[WAVEFORM]));
    assert(beforePolicy.manual == (1u << WAVEFORM));
    go(PRESETS);
    focused = settingRow(NULL, STREAM);
    panelKey(VK_LEFT);
    panelKey(VK_RIGHT);
    arrangeClient();
    assert(mode == previous && dtv_equal(&dockTree, &before));
    assert(dtp_same(dockPolicy, beforePolicy) && !memcmp(&dockGeom,&beforeGeom,sizeof dockGeom));
    go(LAYOUT);
    focused = settingRow(NULL, EQUALIZE);
    panelKey(VK_LEFT);
    panelKey(VK_RIGHT);
    arrangeClient();
    assert(dtv_equal(&dockTree, &before) && dtp_same(dockPolicy, beforePolicy));
    assert(!memcmp(&dockGeom,&beforeGeom,sizeof dockGeom));
    panelKey(VK_RETURN);
    arrangeClient();
    assert(dockPersist && !dockPolicy.manual && !dockPolicy.assist);
    assert(dockTree.active == before.active && meterList[0] == previous && meterList[1] == WAVEFORM);
    assert(!dtv_equal(&dockTree, &before) && dtv_validate(&dockTree, before.active, NULL));
    assert(abs(dt_w(dockGeom.pane[previous]) - dt_w(dockGeom.pane[WAVEFORM])) <= 1);
    assert(dockTree.canonical.node[dockTree.canonical.root].ratio == DT_RATIO / 2);
    assert(dt_w(dockGeom.pane[previous]) > dt_w(beforeGeom.pane[previous]));
    printf("Keyboard Equal sizes: %d/%d -> %d/%d px; arrows unchanged, manual reset\n",
           dt_w(beforeGeom.pane[previous]),dt_w(beforeGeom.pane[WAVEFORM]),
           dt_w(dockGeom.pane[previous]),dt_w(dockGeom.pane[WAVEFORM]));
    fflush(stdout);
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
    int anchorRow = settingRow(NULL, ANCHOR);
    clickRow(anchorRow, 310, 51);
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
        resizeTestClient(px(600),px(300));
        assert(action(px(202), px(21), dockGeom.area.r) == QUICK_SNAP);
        snapGrid = 1;
        for (int j = 0; j < 9; j++)
            assert(action(px(30 + j % 3 * 44), px(21 + j / 3 * 30), dockGeom.area.r) == QUICK_ZONE + j);
        snapGrid = 0;
    }
    scale = 1;
    go(PRESETS);
    clickRow(settingRow(NULL,STREAM),290,15);
    assert(meterCount == 3 && meterList[0] == WAVEFORM && meterList[1] == LEVELS && meterList[2] == LONG_TRACE);
    assert(work.paint[WAVEFORM].palette == RAINBOW && dynamics.waveInk == BY_BRIGHTNESS);
    for (int step = 2; step <= 4; step++) {
        scale = step * .5;
        testSwapAndResize();
        clickRow(settingRow(NULL,STREAM),290,15);
    }
    scale = 1;
    clickRow(settingRow(NULL,SLOTS),167,15);
    assert(slot == 11);
    clickRow(settingRow(NULL,SLOTS),265,15);
    assert(slot == 0);
    shortcutMode(LEVELS);
    assert(!showing(LEVELS));
    shortcutMode(LEVELS);
    assert(showing(LEVELS));
    for (int i = 0; i < MODE_COUNT; i++)
        if (!showing(i)) flipMeter(i);
    assert(meterCount == MAX_PANES);
    for (int shape = TILES; shape <= DOWN; shape++) {
        setDockShape(shape);
        resizeTestClient(970, 400);
        assert(dividerCount == meterCount - 1 && dockGeom.mask == (1u << MODE_COUNT) - 1);
        int64_t area=0;
        for (int i = 0; i < meterCount; i++) {
            RECT a = panes[i];
            DTRect rect=rectToDT(a),plotRect=dockGeom.plot[meterList[i]];
            assert(paneAt((POINT){(a.left + a.right) / 2, (a.top + a.bottom) / 2}) == i);
            assert(dt_contains(dockGeom.area,rect)&&dt_contains(rect,plotRect));
            assert(dt_w(plotRect)>0&&dt_h(plotRect)>0);
            for(int k=0;k<i;k++) assert(!dt_overlap(rect,rectToDT(panes[k])));
            area+=(int64_t)dt_w(rect)*dt_h(rect);
        }
        assert(area==(int64_t)dt_w(dockGeom.area)*dt_h(dockGeom.area));
        assert(dt_w(dockGeom.plot[LEVELS])<=px(128) && dt_w(dockGeom.plot[STEREO])<=px(280));
    }
    go(DISPLAY);
    clickRow(settingRow(&display.live,CHOICES),380,15);
    assert(display.live && rowCount() == 5);

    go(METERS);
    clickRow(WAVEFORM,117,15);
    assert(tab == TUNE && tune == WAVEFORM);

    clickAt(20, 30);
    assert(tab == METERS);
    clickRow(LEVELS,115,15);
    assert(tune == LEVELS);

    // Dynamic color stays in normal settings; timing controls are Advanced.
    int dynamicRow=settingRow(&dynamics.reactiveBars,TOGGLE);
    int reactive = dynamics.reactiveBars;
    clickRow(dynamicRow,420,15);
    assert(dynamics.reactiveBars != reactive);
    assert(!advancedOpen[tune]);
    for (int i=0;i<rowCount();++i) assert(rowAt(i).value!=&style.rmsTime);
    focused=settingRow(NULL, ADVANCED);
    panelKey(VK_RIGHT);
    assert(!advancedOpen[tune]);
    panelKey(VK_RETURN);
    assert(advancedOpen[tune]);
    focused=settingRow(&style.rmsTime,VALUE);
    int timing=style.rmsTime;
    panelKey(VK_RIGHT);assert(style.rmsTime>timing);
    panelKey(VK_LEFT);assert(style.rmsTime==timing);
    clickRow(settingRow(NULL,ADVANCED),290,15);
    assert(!advancedOpen[tune]);
    for (int i=0;i<rowCount();++i) assert(rowAt(i).value!=&style.rmsTime);
    assert(settingRow(&dynamics.reactiveBars,TOGGLE)>=0);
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
    clickRow(settingRow(&opt.light,CHOICES),380,13);
    assert(opt.light);

    int shared = opt.palette;
    unsigned start = opt.start;
    CsgBank savedBank=gradientBank;
    clickRow(settingRow(&opt.palette,CHOICES),437,13);
    assert(picking && picker.meter==CSG_GLOBAL);
    pickerClose(0);
    assert(opt.palette == shared && opt.start == start);
    assert(!memcmp(&gradientBank,&savedBank,sizeof savedBank));
    Paint original = work.paint[WAVEFORM];
    pickerBegin(WAVEFORM, 1);
    CsgGradient rainbow=gradientDraft.value;
    assert(rainbow.count==7 && rainbow.stop[picker.index].pos == 500);
    pickerClick(30, 410);
    assert(csg_delta(&gradientDraft)>0 && pickerSelectedColor()==swatches[0]);
    assert(!memcmp(&original,&work.paint[WAVEFORM],sizeof original));
    pickerKey(VK_ESCAPE);
    assert(!picking && !memcmp(&original, &work.paint[WAVEFORM], sizeof original));
    assert(!memcmp(&gradientBank,&savedBank,sizeof savedBank));
    pickerBegin(WAVEFORM, 0);
    assert(csg_equal(&rainbow,&gradientDraft.value) && gradientDraft.value.stop[picker.index].pos==0);
    pickerClick(30, 410);
    CsgGradient edited=gradientDraft.value;
    assert(csg_delta(&gradientDraft)>0 && edited.count==7 && edited.stop[picker.index].color==swatches[0]);
    pickerKey(VK_RETURN);
    assert(!picking && work.paint[WAVEFORM].palette == CUSTOM);
    const CsgEntry *stored=gradientStored(WAVEFORM);
    assert(stored && csg_equal(&stored->gradient,&edited));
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
