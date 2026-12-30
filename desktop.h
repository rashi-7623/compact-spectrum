#include <shellapi.h>
#include <shlobj.h>
#include <exdisp.h>
static RECT savedRect;
static int covered;
static UINT taskCreated;
static HRGN previous;
static ULONGLONG checkDesktop;
static NOTIFYICONDATAW tray;
static void trayAdd(void) {
    tray.cbSize = sizeof tray;
    tray.hWnd = window;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray.uCallbackMessage = WM_APP + 1;
    tray.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101));
    lstrcpyW(tray.szTip, L"Compact Spectrum | Click for settings");
    Shell_NotifyIconW(NIM_ADD, &tray);
}
static void changeMode(int m) {
    for (int i = 0; i < MAX_PANES - 1; i++)
        if (*extraSlot(i) == m + 1) *extraSlot(i) = mode + 1;
    mode = m;
    if (m == LEVELS) opt.meters = 1;
    paused = 0;
    wasSilent = 0;
    resetGraph = 1;
    repaint = 1;
    changed();
    if (panel) InvalidateRect(panel, NULL, FALSE);
}
static void shortcutMode(int id) {
    if (id != LEVELS) {
        changeMode(id);
        return;
    }
    flipMeter(LEVELS);
    changed();
    if (panel) InvalidateRect(panel, NULL, FALSE);
}
// Read the desktop through Explorer's public folder-view interface. Coordinates
// are relative to the shell view, which may span negative monitor coordinates.
static BOOL CALLBACK findDesktopList(HWND host, LPARAM target) {
    HWND view = FindWindowExW(host, NULL, L"SHELLDLL_DefView", NULL);
    if (view) {
        HWND icons = FindWindowExW(view, NULL, L"SysListView32", NULL);
        if (icons) {
            *(HWND *)target = icons;
            return FALSE;
        }
    }
    return TRUE;
}
static HRGN desktopIcons(void) {
    IShellWindows *shell = NULL;
    IDispatch *desktop = NULL;
    IServiceProvider *services = NULL;
    IShellBrowser *browser = NULL;
    IShellView *view = NULL;
    IFolderView2 *folder = NULL;
    VARIANT location = {0}, empty = {0};
    V_VT(&location) = VT_I4;
    V_I4(&location) = CSIDL_DESKTOP;
    LONG unused;
    HWND hwnd = NULL;
    POINT origin = {0}, spacing = {0};
    DWORD flags = 0;
    HRGN icons = NULL;
    int count, ok = 0;
#define SHELL_OK(call)                                                                                       \
    if ((call) != S_OK) goto done
    SHELL_OK(CoCreateInstance(&CLSID_ShellWindows, NULL, CLSCTX_LOCAL_SERVER, &IID_IShellWindows,
                              (void **)&shell));
    SHELL_OK(IShellWindows_FindWindowSW(shell, &location, &empty, SWC_DESKTOP, &unused, SWFO_NEEDDISPATCH,
                                        &desktop));
    SHELL_OK(IDispatch_QueryInterface(desktop, &IID_IServiceProvider, (void **)&services));
    SHELL_OK(IServiceProvider_QueryService(services, &SID_STopLevelBrowser, &IID_IShellBrowser,
                                           (void **)&browser));
    SHELL_OK(IShellBrowser_QueryActiveShellView(browser, &view));
    // IOleWindow::GetWindow can reject cross-apartment calls. Use the
    // desktop list for the origin only, and IFolderView2 for item positions.
    EnumWindows(findDesktopList, (LPARAM)&hwnd);
    if (!hwnd || !ClientToScreen(hwnd, &origin)) {
        origin.x = GetSystemMetrics(SM_XVIRTUALSCREEN);
        origin.y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    }
    SHELL_OK(IShellView_QueryInterface(view, &IID_IFolderView2, (void **)&folder));
    SHELL_OK(IFolderView2_ItemCount(folder, SVGIO_ALLVIEW, &count));
    IFolderView2_GetCurrentFolderFlags(folder, &flags);
    if (flags & FWF_NOICONS) count = 0;
    if (IFolderView2_GetSpacing(folder, &spacing) != S_OK || spacing.x <= 0 || spacing.y <= 0) {
        spacing.x = GetSystemMetrics(SM_CXICONSPACING);
        spacing.y = GetSystemMetrics(SM_CYICONSPACING);
    }
    icons = CreateRectRgn(0, 0, 0, 0);
    if (!icons) goto done;
    // Include the text beneath each icon. Some view modes report the image's
    // leading edge, others the cell's, so leave room on the left for labels.
    int iconSize = GetSystemMetrics(SM_CXICON);
    FOLDERVIEWMODE viewMode;
    IFolderView2_GetViewModeAndIconSize(folder, &viewMode, &iconSize);
    int inset = max(0, spacing.x - iconSize) / 2;
    for (int i = 0; i < count; ++i) {
        PITEMID_CHILD item = NULL;
        POINT p;
        SHELL_OK(IFolderView2_Item(folder, i, &item));
        HRESULT hr = IFolderView2_GetItemPosition(folder, item, &p);
        CoTaskMemFree(item);
        SHELL_OK(hr);
        p.x += origin.x;
        p.y += origin.y;
        HRGN cell = CreateRectRgn(p.x - inset - 3, p.y - 4, p.x + spacing.x + 3, p.y + spacing.y + 4);
        if (!cell) goto done;
        int result = CombineRgn(icons, icons, cell, RGN_OR);
        DeleteObject(cell);
        if (result == ERROR) goto done;
    }
    ok = 1;
done:
#undef SHELL_OK
    if (folder) IFolderView2_Release(folder);
    if (view) IShellView_Release(view);
    if (browser) IShellBrowser_Release(browser);
    if (services) IServiceProvider_Release(services);
    if (desktop) IDispatch_Release(desktop);
    if (shell) IShellWindows_Release(shell);
    if (!ok && icons) DeleteObject(icons);
    return ok ? icons : NULL;
}
// Explorer can stall during a restart. Never wait for it in the audio or UI loop.
static SRWLOCK iconLock = SRWLOCK_INIT;
static HRGN iconMask;
static int scanningIcons, discardIcons;
static ULONGLONG scanAt;
static DWORD WINAPI scanIcons(void *unused) {
    (void)unused;
    HRGN fresh = NULL;
    if (SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) {
        fresh = desktopIcons();
        CoUninitialize();
    }
    AcquireSRWLockExclusive(&iconLock);
    if (fresh && !discardIcons) {
        if (iconMask) DeleteObject(iconMask);
        iconMask = fresh;
    } else if (fresh)
        DeleteObject(fresh);
    scanningIcons = 0;
    ReleaseSRWLockExclusive(&iconLock);
    return 0;
}
static void clearDesktopRegions(void) {
    if (previous) DeleteObject(previous);
    previous = NULL;
    AcquireSRWLockExclusive(&iconLock);
    discardIcons = 1;
    if (iconMask) DeleteObject(iconMask);
    iconMask = NULL;
    scanAt = 0;
    ReleaseSRWLockExclusive(&iconLock);
}
static void subtractIcons(HRGN region) {
    static int dragging, wasDown;
    int down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    if (down && !wasDown) {
        POINT p;
        WCHAR name[64];
        dragging = GetCursorPos(&p) && GetClassNameW(WindowFromPoint(p), name, 64) &&
                   !lstrcmpW(name, L"SysListView32");
    }
    if (!down && dragging) {
        scanAt = 0;
        dragging = 0;
    }
    wasDown = down;
    AcquireSRWLockExclusive(&iconLock);
    if (!scanningIcons && GetTickCount64() >= scanAt) {
        discardIcons = 0;
        scanAt = GetTickCount64() + 3000;
        scanningIcons = QueueUserWorkItem(scanIcons, NULL, WT_EXECUTEDEFAULT);
    }
    if (iconMask) {
        OffsetRgn(region, monitorRect.left, monitorRect.top);
        CombineRgn(region, region, iconMask, RGN_DIFF);
        OffsetRgn(region, -monitorRect.left, -monitorRect.top);
    } else {
        // Before the first successful query, reserve the default icon columns.
        HRGN strip =
            CreateRectRgn(0, 0, 2 * GetSystemMetrics(SM_CXICONSPACING), monitorRect.bottom - monitorRect.top);
        if (strip) {
            CombineRgn(region, region, strip, RGN_DIFF);
            DeleteObject(strip);
        }
    }
    ReleaseSRWLockExclusive(&iconLock);
}
// Exclude application windows and any auto-hide taskbars that have slid into view.
static BOOL CALLBACK subtractApp(HWND h, LPARAM data) {
    if (h == window || h == deskTools || !IsWindowVisible(h) || IsIconic(h)) return TRUE;
    WCHAR name[128];
    GetClassNameW(h, name, 128);
    if (!lstrcmpW(name, L"Progman") || !lstrcmpW(name, L"WorkerW") || !lstrcmpW(name, L"tooltips_class32") ||
        !lstrcmpW(name, L"SysShadow"))
        return TRUE;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    if (cloaked) return TRUE;
    RECT r;
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r)) && !GetWindowRect(h, &r))
        return TRUE;
    if (!IntersectRect(&r, &r, &monitorRect)) return TRUE;
    OffsetRect(&r, -monitorRect.left, -monitorRect.top);
    HRGN cut = CreateRectRgnIndirect(&r);
    if (!cut) return TRUE;
    int result = CombineRgn((HRGN)data, (HRGN)data, cut, RGN_DIFF);
    DeleteObject(cut);
    return result != NULLREGION;
}
static void updateDesktop(void) {
    if (!locked || GetTickCount64() < checkDesktop) return;
    checkDesktop = GetTickCount64() + 90;
    if (IsIconic(window) || !IsWindowVisible(window)) ShowWindow(window, SW_SHOWNOACTIVATE);
    MONITORINFO mi = {sizeof mi};
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi)) return;
    RECT a = mi.rcWork;
    int pad = max(0, min(100, style.desktopMargin));
    pad = min(pad, max(0, min(a.right - a.left - 100, a.bottom - a.top - 70) / 2));
    InflateRect(&a, -pad, -pad);
    int w = a.right - a.left, h = a.bottom - a.top;
    if (!EqualRect(&a, &monitorRect)) {
        monitorRect = a;
        scanAt = 0;
        SetWindowPos(window, HWND_TOPMOST, a.left, a.top, w, h,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED);
    }
    HRGN region = CreateRectRgn(0, 0, w, h);
    if (!region) return;
    EnumWindows(subtractApp, (LPARAM)region);
    RECT visible;
    if (style.iconSafe) subtractIcons(region);
    covered = GetRgnBox(region, &visible) == NULLREGION;
    if (!previous || !EqualRgn(region, previous)) {
        if (!previous) previous = CreateRectRgn(0, 0, 0, 0);
        CombineRgn(previous, region, NULL, RGN_COPY);
        if (!SetWindowRgn(window, region, TRUE)) {
            DeleteObject(region);
            if (previous) DeleteObject(previous);
            previous = NULL;
        }
        repaint = 1;
    } else
        DeleteObject(region);
}
static void setLock(int value) {
    if (value == locked) return;
    covered = 0;
    if (value) {
        if (IsIconic(window) || IsZoomed(window)) ShowWindow(window, SW_RESTORE);
        GetWindowRect(window, &savedRect);
        locked = 1;
        expanded = 0;
        SetWindowLongPtrW(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowLongPtrW(window, GWL_EXSTYLE,
                          WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_APPWINDOW | WS_EX_NOACTIVATE);
        hotkeyRegistered = RegisterHotKey(window, 42, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'M');
        SetRectEmpty(&monitorRect);
        checkDesktop = 0;
        updateDesktop();
    } else {
        if (deskTools) ShowWindow(deskTools, SW_HIDE);
        if (hotkeyRegistered) UnregisterHotKey(window, 42);
        hotkeyRegistered = 0;
        SetWindowRgn(window, NULL, TRUE);
        clearDesktopRegions();
        SetWindowLongPtrW(window, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowLongPtrW(window, GWL_EXSTYLE, WS_EX_LAYERED | WS_EX_APPWINDOW);
        int w = opt.width, h = opt.height;
        SetWindowPos(window, pin ? HWND_TOPMOST : HWND_NOTOPMOST, savedRect.left, savedRect.top,
                     savedRect.right - savedRect.left, savedRect.bottom - savedRect.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        locked = 0;
        if (dock.anchor)
            snapTo(dock.anchor, -1);
        else
            resizeMain(w, h);
    }
    appearance();
    changed();
    resetGraph = 1;
    if (panel) InvalidateRect(panel, NULL, FALSE);
}
static void trayMenu(void) {
    HMENU menu = CreatePopupMenu();
    POINT p;
    GetCursorPos(&p);
    AppendMenuA(menu, MF_STRING, 1, "Settings...");
    AppendMenuA(menu, MF_STRING, 2, locked ? "Unlock desktop" : "Lock to desktop");
    AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < MODE_COUNT; i++)
        AppendMenuA(menu, MF_STRING | ((i == LEVELS ? opt.meters : (int)mode == i) ? MF_CHECKED : 0), 10 + i,
                    i == LEVELS ? "RMS && Peak" : modes[i]);
    AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuA(menu, MF_STRING, 3, "Exit");
    SetForegroundWindow(panel && IsWindowVisible(panel) ? panel : window);
    int k = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, window, NULL);
    DestroyMenu(menu);
    PostMessageW(window, WM_NULL, 0, 0);
    if (k == 1) openPanel();
    if (k == 2) setLock(!locked);
    if (k == 3) DestroyWindow(window);
    if (k >= 10 && k < 10 + MODE_COUNT) shortcutMode(k - 10);
}
