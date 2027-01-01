#define _WIN32_WINNT 0x0A00
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <dwmapi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static const GUID enumerator = {0xbcde0395, 0xe52f, 0x467c, {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}};
static const GUID devices = {0xa95664d2, 0x9614, 0x4f35, {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}};
static const GUID clientID = {0x1cb9ad4c, 0xdbfa, 0x4c32, {0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2}};
static const GUID captureID = {0xc8adbd64, 0xe71e, 0x48a0, {0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17}};
static IMMDeviceEnumerator *list;
static IAudioClient *client;
static IAudioCaptureClient *capture;
static LPWSTR endpoint;
static int channels, bits, fp;
static double *ring;
static size_t cursor;
enum { LONG_TRACE_CAPACITY = 34560 }; // 180 ms at 192 kHz.
static double *longRing;
static int longCursor, longQuiet = LONG_TRACE_CAPACITY, longDirty = 1;
static ULONGLONG captureEnd; // The live ring clock; advances even while the displayed trace is frozen.
static ULONGLONG checkAt, lastPacket;
static HWND window;
static RECT monitorRect;
#define COMPACT_NATIVE_WAVE_BASS 1
#define COMPACT_NATIVE_DOCK 1
#define COMPACT_NATIVE_BACKGROUND 1
// Only regression fixtures exercise the archived renderer or disabled preview.
#if defined(COMPACT_DESKTOP_MOCK_TEST) || defined(COMPACT_DISABLED_TEST)
#define COMPACT_DESKTOP_FIXTURE 1
#endif
#include "meter_core.h"
#include "pacing.h"
#include "flow_trace.h"
#include "motion.h"
static BOOL systemMotion = TRUE;
#define uiMotion (animationMode == 0 ? systemMotion : animationMode == 1)
static void readMotionPreference(void) {
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &systemMotion, 0);
}
#include <commdlg.h>
static int restoreLock, hotkeyRegistered, pressed, pin, quit, hover = -1;
static POINT origin;
static size_t quietSamples;
static int silent, wasSilent, repaint = 1, received;
static HWND panel;
static int panelMoving;
#include "modal_pulse.h"
static double dpi = 1;
static WCHAR ini[MAX_PATH];
static int dirty, saveFailed;
static ULONGLONG saveAt;
static HFONT ui, axis, mono, barFont;
static void openPanel(void);
static void meterMenu(int id, HWND owner);
static void meterMenuAt(int id,HWND owner,POINT at,int type);
static int popupGestureActive(void);
static int measureNativeMenu(MEASUREITEMSTRUCT *);
static int drawNativeMenu(DRAWITEMSTRUCT *);
static int routeMenuMeasure(HWND,MEASUREITEMSTRUCT *);
static int routeMenuDraw(HWND,DRAWITEMSTRUCT *);
struct MenuSkin;
static struct MenuSkin *menuSkin(HMENU);
static LRESULT nativeMenuChar(HMENU,int);
static void changed(void) {
    repaint = 1;
    dirty = 1;
    saveAt = GetTickCount64() + 350;
}
typedef struct {
    int anchor, depth;
    RECT floating;
    WCHAR device[CCHDEVICENAME];
} Dock;
static Dock dock = {.depth = 180};
static int applyingDock;
static WCHAR background[2048];
#include "gradient_io.h"
#include "dock_io.h"
#include "background_io.h"
// One immutable snapshot per save. The UI never waits for profile I/O except at exit.
static struct {
    Settings settings;
    Display display;
    Options options;
    Arrangement arrangement;
    Workspace workspace;
    CsgBank gradients;
    int writeGradients;
    DTVState tree;
    DTPPolicy policy;
    int writeTree,writePolicy,preservePolicy;
    E2Background background;
    int writeBackground;
    Dock dock;
    Dynamics dynamics;
    Visual style;
    int mode, locked, animation;
    POINT monitor;
    WCHAR path[2048];
} pending;
static HANDLE writer;
// Stage all records in a unique file alongside the original, preserving
// unknown sections and legacy keys. Neither a failed read nor a failed write
// is permission to replace an existing profile with an empty one.
static void discardProfileTemp(const WCHAR *temp) {
    SetFileAttributesW(temp, FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(temp);
}
static int prepareProfile(WCHAR temp[MAX_PATH]) {
    if (!*ini) return 0;
    WCHAR directory[MAX_PATH];
    lstrcpynW(directory, ini, MAX_PATH);
    WCHAR *slash = wcsrchr(directory, L'\\');
    if (!slash || slash == directory) return 0;
    *slash = 0;
    DWORD attributes = GetFileAttributesW(ini);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) return 0;
    } else if (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
        return 0;
    if (!GetTempFileNameW(directory, L"CSP", 0, temp)) return 0;
    if (attributes != INVALID_FILE_ATTRIBUTES && !CopyFileW(ini, temp, FALSE)) {
        discardProfileTemp(temp);
        return 0;
    }
    return 1;
}
static int publishProfile(const WCHAR *temp, int ok) {
    // Clear the INI cache even before discarding a failed temporary file.
    // The cache-flush call returns zero by design; check the actual file flush.
    WritePrivateProfileStringW(NULL, NULL, NULL, temp);
    if (ok) {
        HANDLE file = CreateFileW(temp, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        ok = file != INVALID_HANDLE_VALUE;
        if (ok) {
            ok = FlushFileBuffers(file);
            ok &= CloseHandle(file);
        }
    }
    // Same-directory replacement is one rename, never delete + rename.
    if (ok) ok = MoveFileExW(temp, ini, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (ok)
        WritePrivateProfileStringW(NULL, NULL, NULL, ini);
    else
        discardProfileTemp(temp);
    return ok;
}
static DWORD WINAPI storeProfile(void *unused) {
    (void)unused;
    WCHAR temp[MAX_PATH];
    if (!prepareProfile(temp)) return 0;
#define WRITE(key, field)                                                                                    \
    WritePrivateProfileStructW(L"Compact", key, &pending.field, sizeof pending.field, temp)
    BOOL ok = WRITE(L"media1", path);
    ok &= WRITE(L"display1", display);
    ok &= WRITE(L"animation1", animation);
    ok &= WRITE(L"visual1", style);
    ok &= WRITE(L"dynamics1", dynamics);
    ok &= WRITE(L"dock1", dock);
    ok &= WRITE(L"options1", options);
    ok &= WRITE(L"workspace1", workspace);
    if (pending.writeGradients) ok &= writeGradientRecord(temp, L"Compact", L"gradient1", &pending.gradients);
    if(pending.writeBackground)ok &= writeBackgroundRecord(temp,L"Compact",L"background2",pending.background);
    ok &= WRITE(L"arrangement1", arrangement);
    if(pending.writeTree)ok &= writeDockPair(temp,L"Compact",L"tree2",L"Compact",L"dockPolicy1",
                                             &pending.tree,pending.policy,pending.writePolicy,pending.preservePolicy);
    ok &= WritePrivateProfileStringW(L"Compact", L"desktop", pending.locked ? L"1" : L"0", temp);
    if (pending.locked) ok &= WRITE(L"monitor", monitor);
    WCHAR number[12];
    wsprintfW(number, L"%u", (unsigned)pending.mode);
    ok &= WritePrivateProfileStringW(L"Compact", L"mode", number, temp);
    ok &= WRITE(L"settings1", settings);
#undef WRITE
    return publishProfile(temp, ok);
}
static void finishSave(int wait) {
    if (!writer || WaitForSingleObject(writer, wait ? INFINITE : 0) != WAIT_OBJECT_0) return;
    DWORD ok = 0;
    GetExitCodeThread(writer, &ok);
    CloseHandle(writer);
    writer = NULL;
    saveFailed = !ok;
    if (ok && pending.writeGradients) gradientRecordKnown = 1;
    if (ok && pending.writePolicy) dockPolicyKnown = 1;
    if (ok && pending.writeBackground) backgroundRecord=E2_KNOWN;
    if (!ok) {
        dirty = 1;
        saveAt = GetTickCount64() + 2000;
    }
    if (panel && IsWindowVisible(panel)) InvalidateRect(panel, NULL, FALSE);
}
static void saveSettings(void) {
    if (!dirty || writer) return;
    pending.writeTree=dockSnapshot(&pending.tree);
    if(dockPersist&&!dockOpaque&&!pending.writeTree){saveFailed=1;saveAt=GetTickCount64()+2000;return;}
    pending.policy=dockPolicy;
    pending.preservePolicy=dockPolicyOpaque;
    pending.writePolicy=pending.writeTree&&!dockPolicyOpaque&&(dockPolicyKnown||dockPolicy.assist||dockPolicy.manual);
    if(pending.writeTree&&!dtp_valid(&pending.tree,pending.policy)){saveFailed=1;saveAt=GetTickCount64()+2000;return;}
    pending.background=backgroundValues();
    pending.writeBackground=backgroundRecord!=E2_OPAQUE&&(backgroundRecord==E2_KNOWN||backgroundEdited);
    pending.settings = opt;
    pending.settings.peak = hold;
    pending.settings.pinned = pin;
    pending.style = style;
    pending.dynamics = dynamics;
    pending.dock = dock;
    pending.options = options;
    pending.workspace = work;
    migrateWorkspaceInk(&pending.workspace);
    gradientSnapshot(&pending.gradients, &pending.settings, &pending.style, &pending.workspace, 0x1ff);
    pending.writeGradients = !gradientOpaque && (gradientRecordKnown || gradientAny(&pending.gradients));
    pending.arrangement = layout;
    pending.display = display;
    pending.mode = mode;
    pending.locked = locked;
    pending.monitor =
        (POINT){(monitorRect.left + monitorRect.right) / 2, (monitorRect.top + monitorRect.bottom) / 2};
    pending.animation = animationMode;
    memcpy(pending.path, background, sizeof background);
    dirty = 0;
    writer = CreateThread(NULL, 0, storeProfile, NULL, 0, NULL);
    if (!writer) {
        dirty = saveFailed = !storeProfile(NULL);
        if (!saveFailed && pending.writeGradients) gradientRecordKnown = 1;
        if (!saveFailed && pending.writePolicy) dockPolicyKnown = 1;
        if (!saveFailed && pending.writeBackground) backgroundRecord=E2_KNOWN;
        saveAt = GetTickCount64() + 2000;
    }
}
static void loadSettings(void) {
    dropLegacyDock();dockOpaque=dockPersist=dockPolicyOpaque=dockPolicyKnown=0;
    gradientClearAll();
    gradientOpaque = gradientRecordKnown = 0;
    backgroundRecord=E2_MISSING;backgroundEdited=0;setBackgroundValues(e2_defaults(),0);
    opt = defaults;
    mode = SCOPE;
    options = studio;
    pin = defaults.pinned;
    style = automatic;
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", ini, MAX_PATH);
    if (!len || len > MAX_PATH - 32) {
        ini[0] = 0;
        return;
    }
    lstrcatW(ini, L"\\CompactSpectrum");
    CreateDirectoryW(ini, NULL);
    lstrcatW(ini, L"\\settings.ini");
    DWORD attr=GetFileAttributesW(ini);
    int newProfile=attr==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND;
    E2Background savedBackground;
    backgroundRecord=readBackgroundRecord(ini,L"Compact",L"background2",&savedBackground);
    setBackgroundValues(savedBackground,0);
    restoreLock = GetPrivateProfileIntW(L"Compact", L"desktop", 0, ini) == 1;
    mode = GetPrivateProfileIntW(L"Compact", L"mode", SCOPE, ini);
    if ((unsigned)mode >= MODE_COUNT) mode = 0;
    Settings v;
    Options o;
    int settingsOK = GetPrivateProfileStructW(L"Compact", L"settings1", &v, sizeof v, ini) && validSettings(v);
    if (settingsOK) opt = v;
    if (GetPrivateProfileStructW(L"Compact", L"options1", &o, sizeof o, ini) && validOptions(o)) options = o;
    Arrangement restoredLayout;
    if (GetPrivateProfileStructW(L"Compact", L"arrangement1", &restoredLayout, sizeof restoredLayout, ini) &&
        validLayout(restoredLayout))
        layout = restoredLayout;
    Visual restored;
    int visualOK = GetPrivateProfileStructW(L"Compact", L"visual1", &restored, sizeof restored, ini) &&
                   visualValid(restored);
    if (visualOK) style = restored;
    Display saved;
    if (GetPrivateProfileStructW(L"Compact", L"display1", &saved, sizeof saved, ini) && displayValid(saved))
        display = saved;
    else {
        upgradeVisual();
        changed();
    }
    // When first docking an existing narrow window, preserve the user's strip height.
    if (opt.height >= 80 && opt.height <= 300) dock.depth = opt.height;
    Dock savedDock;
    if (GetPrivateProfileStructW(L"Compact", L"dock1", &savedDock, sizeof savedDock, ini) &&
        (unsigned)savedDock.anchor <= 8 && savedDock.depth >= 80 && savedDock.depth <= 900) {
        dock = savedDock;
        dock.device[CCHDEVICENAME - 1] = 0;
    }
    Dynamics dyn;
    if (GetPrivateProfileStructW(L"Compact", L"dynamics1", &dyn, sizeof dyn, ini) && validDynamics(dyn))
        dynamics = dyn;
    else if (style.waveColor)
        dynamics.waveInk = BY_TIME;
    int motion;
    if (GetPrivateProfileStructW(L"Compact", L"animation1", &motion, sizeof motion, ini) &&
        (unsigned)motion <= 2)
        animationMode = motion;
    int workspaceOK = GetPrivateProfileStructW(L"Compact", L"workspace1", &work, sizeof work, ini) &&
                      validWorkspace(work);
    if (!workspaceOK) {
        if(newProfile)work=INITIAL_WORKSPACE;else legacyWorkspace();
        if (dynamics.peakMs == 35) dynamics.peakMs = 10;
        changed();
    }
    migrateWorkspaceInk(&work);
    static CsgBank loaded;
    memset(&loaded, 0, sizeof loaded);
    int gradientStatus = readGradientRecord(ini, L"Compact", L"gradient1", &loaded);
    gradientOpaque = gradientStatus < 0;
    gradientRecordKnown = gradientStatus == 1;
    if (gradientRecordKnown)
        gradientAdopt(&loaded, (workspaceOK ? 0xff : 0) | (settingsOK && visualOK ? 0x100 : 0));
    restoreDockRecord(L"Compact",L"tree2");
    hold = opt.peak;
    pin = opt.pinned;
}
#ifdef COMPACT_DESKTOP_FIXTURE
static void desktopSetOpacity(int value);
#endif
static void appearance(void) {
    int dark = !opt.light;
    DwmSetWindowAttribute(window, 20, &dark, sizeof dark);
    if (panel) DwmSetWindowAttribute(panel, 20, &dark, sizeof dark);
    SetLayeredWindowAttributes(window, RGB(1, 2, 3),
#ifdef COMPACT_DESKTOP_FIXTURE
                               (BYTE)round(2.55 * opt.opacity),
                               LWA_ALPHA | (opt.clear ? LWA_COLORKEY : 0));
    desktopSetOpacity((int)round(2.55*style.desktopOpacity));
#else
                               (BYTE)round(2.55 * (locked ? style.desktopOpacity : opt.opacity)),
                               LWA_ALPHA | ((locked || opt.clear) ? LWA_COLORKEY : 0));
#endif
}
static void fonts(void) {
    scale = dpi * opt.zoom / 100.;
    if (ui) {
        DeleteObject(ui);
        DeleteObject(axis);
        DeleteObject(mono);
        DeleteObject(barFont);
    }
    barFont = CreateFontA(-px(26), 0, 0, 0, 500, 0, 0, 0, 0, 0, 0, 4, 0, "Segoe UI");
    ui = CreateFontA(-px(12), 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 5, 0, "Segoe UI");
    axis = CreateFontA(-px(11), 0, 0, 0, 300, 0, 0, 0, 0, 0, 0, 5, 0, "Segoe UI");
    mono = CreateFontA(-px(12), 0, 0, 0, 300, 0, 0, 0, 0, 0, 0, 5, 0, "Consolas");
}
static int adjustingSize;
static void resizeMain(int width, int height) {
    if (locked) return;
    if (IsZoomed(window)) ShowWindow(window, SW_RESTORE);
    RECT a, r;
    GetWindowRect(window, &r);
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi);
    a = mi.rcWork;
    int w = min(a.right - a.left, max(px(265), round(width * dpi)));
    int h = min(a.bottom - a.top, max(px(104), round(height * dpi)));
    adjustingSize++;
    SetWindowPos(window, NULL, max(a.left, min(r.left, a.right - w)), max(a.top, min(r.top, a.bottom - h)), w,
                 h, SWP_NOZORDER | SWP_NOACTIVATE);
    adjustingSize--;
}

#include "media.h"
#include "placement.h"
#include "layout.h"
#ifndef COMPACT_DESKTOP_FIXTURE
static HWND deskTools;
#endif
static int hidingSettings;
#ifndef COMPACT_DESKTOP_FIXTURE
static void updateDeskTools(void);
#endif
#include "desktop.h"

#include "capture.h"

// These describe what the meter observes, not the OS player's state.
static const char *outputStatus(void) {
    if (paused) return "Display frozen";
    if (!capture || !rate) return "Output capture unavailable";
    if (!silent && lastPacket && GetTickCount64() - lastPacket <= 90) return "Signal detected";
    return "No signal detected";
}
static int hoverMeter = -1;

// Drawing and hit testing share the same bounds at all window sizes and DPI scales.
enum { QUICK_SETTINGS = 5, QUICK_DESKTOP, QUICK_FIT, QUICK_LAYOUT, QUICK_MAX, QUICK_SNAP, QUICK_CONTROLS, QUICK_ZONE };
static int showHandle, keyboardTools, snapGrid;
static int mainMenuFocus=-1,mainKeyFocus,mainClickMeter=-1;
static int focusMeterID(void){
    if((unsigned)mainMenuFocus<MODE_COUNT&&showing(mainMenuFocus))return mainMenuFocus;
    return meterCount?meterList[0]:mode;
}
static int windowMenuAnchor(HWND h,LPARAM lp,POINT *anchor){
    RECT r;GetClientRect(h,&r);arrange(r.right,r.bottom);
    POINT at={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(at.x==-1&&at.y==-1){
        int id=focusMeterID();
        for(int i=0;i<meterCount;i++)if(meterList[i]==id){
            RECT p=panes[i];at=(POINT){(p.left+p.right)/2,(p.top+p.bottom)/2};
            ClientToScreen(h,&at);*anchor=at;return id;
        }
        return -1;
    }
    *anchor=at;
    if(!ScreenToClient(h,&at))return -1;
    int i=paneAt(at);return i>=0?meterList[i]:-1;
}
static void contextMeterMenu(HWND h,LPARAM lp){
    if(locked||popupGestureActive())return;
    POINT at;int id=windowMenuAnchor(h,lp,&at);
    if(id>=0){mainMenuFocus=id;meterMenuAt(id,h,at,0);}
    repaint=1;
}
static int pointerDragged(POINT p){
    UINT dd=window?GetDpiForWindow(window):96;if(!dd)dd=96;
    return abs(p.x-origin.x)>=max(1,GetSystemMetricsForDpi(SM_CXDRAG,dd))||
           abs(p.y-origin.y)>=max(1,GetSystemMetricsForDpi(SM_CYDRAG,dd));
}
static int nativeMoveLoop, nativeMenuLoop;
static void maximizeWindow(void) {
    if (locked) return;
    if (dock.anchor) snapTo(FREE, -1);
    ShowWindow(window, IsZoomed(window) ? SW_RESTORE : SW_MAXIMIZE);
}
static int dragHeight(int h) { return min(px(64), min(h * 46 / 100, max(px(52), h / 3))); }
static int captionAt(POINT p, int h) {
    RECT lane;
    if(dockChromeCompact)return PtInRect(&dockGrip,p);
    if (compactCaptionLane(&lane)) return PtInRect(&lane, p);
    int limit = dragHeight(h);
    int i = paneAt(p);
    if (meterCount > 1 && i >= 0) {
        if (panes[i].top) return 0;
        // Leave a body target above the first horizontal divider in short stacks.
        limit = min(limit, max(px(5) + 1, panes[i].bottom / 2));
    }
    return p.y < limit && dividerAt(p) < 0;
}
static int action(int x, int y, int w);

static void toggle(int i) {
    repaint = 1;
    if(i==QUICK_CONTROLS){keyboardTools=1;snapGrid=0;return;}
    if (i == QUICK_SNAP) {
        snapGrid = !snapGrid;
        return;
    }
    snapGrid = 0;
    if (i >= QUICK_ZONE && i < QUICK_ZONE + 9) snapTo(anchors[i - QUICK_ZONE], -1);
    if (i == QUICK_MAX) maximizeWindow();
    if (i == 0) DestroyWindow(window);
    if (i == 1) ShowWindow(window, SW_MINIMIZE);
    if (i == 2) {
        pin = !pin;
        SetWindowPos(window, pin ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    }
    if (i == 3) {
        if (!paused) snapshotLongTrace();
        paused = !paused;
        wasSilent = 0;
        if (!paused) {
            suspendBass(&audioHistory);
            resetGraph = 1;
        }
    }
    if (i == 4) hold = !hold;
    if (i == QUICK_DESKTOP) setLock(!locked);
    if (i == QUICK_FIT) fitMonitor();
    if (i == QUICK_LAYOUT) {
        setDockShape((layout.shape+1)%3);
        changed();
        if (panel) InvalidateRect(panel, NULL, FALSE);
    }
    if (i == 5) openPanel();
    if (i == 2 || i == 4) changed();
}
// Settings has a lightweight captured drag. The main caption delegates to
// Windows for Snap Layouts; arm updates before entering its native modal loop.
static HWND movingWindow;
static POINT grabOffset;
// A second input must never enter a modal popup while a press, captured
// editor, drag, native resize or another modal loop owns the gesture. Keep
// that gesture alive; only its release/cancel path may end it.
static int popupGestureActive(void) {
    return pressed||dragGesture||dragPlanValid||movingWindow||nativeMoveLoop||
           nativeMenuLoop||modalDepth||GetCapture()!=NULL;
}
static void beginMove(HWND h, POINT mouse) {
    RECT bounds;
    GetWindowRect(h, &bounds);
    grabOffset = (POINT){mouse.x - bounds.left, mouse.y - bounds.top};
    SetCapture(h);
    movingWindow = h;
}
static void moveToPointer(HWND h, LPARAM lp) {
    POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (ClientToScreen(h, &p))
        SetWindowPos(h, NULL, p.x - grabOffset.x, p.y - grabOffset.y, 0, 0,
                     SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE);
}
static int moveEvent(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCLBUTTONDOWN && wp == HTCAPTION && !IsIconic(h)) {
        beginMove(h, (POINT){GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 1;
    }
    if (movingWindow != h) return 0;
    if (msg == WM_MOUSEMOVE) {
        moveToPointer(h, lp);
        return 1;
    }
    if (msg == WM_LBUTTONUP || msg == WM_CANCELMODE || msg == WM_CAPTURECHANGED) {
        movingWindow = NULL;
        if (GetCapture() == h) ReleaseCapture();
        return msg == WM_LBUTTONUP;
    }
    return 0;
}
static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    RECT r;
    GetClientRect(h, &r);
    if(msg==WM_NCHITTEST||msg==WM_LBUTTONDOWN||msg==WM_RBUTTONUP)arrange(r.right,r.bottom);
    if (flowRecords && (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ||
                        msg == WM_CAPTURECHANGED || msg == WM_MOUSEWHEEL ||
                        (msg == WM_MOUSEMOVE && pressed)))
        FLOW("input", msg, wp);
    if (taskCreated && msg == taskCreated) {
#ifdef COMPACT_DESKTOP_FIXTURE
        desktopInvalidate();trayAdd();
#else
        trayAdd();
#endif
        return 0;
    }
    if (msg == WM_NCLBUTTONDBLCLK && wp == HTCAPTION && !locked) {
        maximizeWindow();
        return 0;
    }
    if (msg == WM_NCLBUTTONDOWN && wp == HTMAXBUTTON && !locked) {
        maximizeWindow();
        return 0;
    }
    if (msg == WM_NCLBUTTONDOWN && wp == HTCAPTION && !locked && dock.anchor) {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        RECT before;
        GetWindowRect(h, &before);
        int delta = p.y - before.top;
        snapTo(FREE, -1);
        RECT restored;
        GetWindowRect(h, &restored);
        int offset =
            MulDiv(p.x - before.left, restored.right - restored.left, max(1, before.right - before.left));
        SetWindowPos(h, NULL, p.x - offset, p.y - delta, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    switch (msg) {
    case WM_MEASUREITEM: if(routeMenuMeasure(h,(MEASUREITEMSTRUCT*)lp))return TRUE;break;
    case WM_DRAWITEM: if(routeMenuDraw(h,(DRAWITEMSTRUCT*)lp))return TRUE;break;
    case WM_MENUCHAR: if(menuSkin((HMENU)lp))return nativeMenuChar((HMENU)lp,LOWORD(wp));break;
    case WM_CONTEXTMENU:
        contextMeterMenu(h,lp);return 0;
    case WM_MOUSEWHEEL:
        // With inactive-window scrolling disabled, Windows can send the wheel
        // to the focused visualizer even when the pointer is over Settings.
        if (panel && IsWindowVisible(panel)) {
            POINT at = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            HWND target = WindowFromPoint(at);
            if (target == panel || IsChild(panel, target)) return SendMessageW(panel, msg, wp, lp);
        }
        break;
    case WM_APP + 3:
        if (dock.anchor) snapTo(dock.anchor, -1);
        return 0;
    case WM_SETTINGCHANGE:
#ifdef COMPACT_DESKTOP_FIXTURE
        desktopInvalidate();
#endif
        if (dock.anchor) PostMessageW(h, WM_APP + 3, 0, 0);
        readMotionPreference();
        break;
    case WM_APP + 1:
        if (lp == WM_RBUTTONUP) trayMenu();
        if (lp == WM_LBUTTONUP) openPanel();
        return 0;
    case WM_APP + 2:
        if (panel && IsWindowVisible(panel)) {
            SetForegroundWindow(panel);
        } else
            openPanel();
        return 0;
    case WM_HOTKEY:
        if (wp == 42) setLock(0);
        return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE){mainClickMeter=-1;mainKeyFocus=0;}
        if(dockChromeCompact&&LOWORD(wp)==WA_INACTIVE){keyboardTools=snapGrid=0;repaint=1;}
        // Hiding an owned settings window can activate its owner synchronously.
        if (locked && !hidingSettings && LOWORD(wp) != WA_INACTIVE &&
            (!panel || ((HWND)lp != panel && !IsWindowVisible(panel))))
            PostMessageW(h, WM_APP + 2, 0, 0);
        break;
    case WM_SYSCOMMAND:
#ifdef COMPACT_DESKTOP_FIXTURE
        if((wp&0xfff0)==SC_MINIMIZE||(wp&0xfff0)==SC_RESTORE)desktopInvalidate();
#else
        if (locked && ((wp & 0xfff0) == SC_MINIMIZE || (wp & 0xfff0) == SC_RESTORE)) {
            PostMessageW(h, WM_APP + 2, 0, 0);
            return 0;
        }
#endif
        break;
    case WM_DPICHANGED: {
#ifdef COMPACT_DESKTOP_FIXTURE
        desktopInvalidate();mainClickMeter=-1;
#else
        mainClickMeter=-1;
#endif
        dockCancelEdit();dockMotionID=-1;
        dpi = LOWORD(wp) / 96.;
        fonts();
        repaint = 1;
        RECT *target = (RECT *)lp;
        if (dock.anchor && !locked)
            PostMessageW(h, WM_APP + 3, 0, 0);
        else if (!locked)
            SetWindowPos(h, NULL, target->left, target->top, target->right - target->left,
                         target->bottom - target->top, SWP_NOACTIVATE | SWP_NOZORDER);
#ifndef COMPACT_DESKTOP_FIXTURE
        else
            checkDesktop = 0;
#endif
        return 0;
    }
    case WM_DISPLAYCHANGE:
#ifdef COMPACT_DESKTOP_FIXTURE
        desktopInvalidate();
#endif
        if (dock.anchor) PostMessageW(h, WM_APP + 3, 0, 0);
#if !defined(COMPACT_DESKTOP_FIXTURE) || defined(COMPACT_DESKTOP_MOCK_TEST)
        checkDesktop = 0;
#endif
        break;
    case WM_ENTERSIZEMOVE:
        if (!locked) releaseDock();
        if (!nativeMoveLoop) {
            nativeMoveLoop = 1;
            beginModalUpdates();
        }
        break;
    case WM_ENTERMENULOOP:
        if (!nativeMenuLoop) {
            nativeMenuLoop = 1;
            beginModalUpdates();
        }
        break;
    case WM_EXITMENULOOP:
        if (nativeMenuLoop) {
            nativeMenuLoop = 0;
            endModalUpdates();
        }
        break;
    case WM_EXITSIZEMOVE:
        if (nativeMoveLoop) {
            nativeMoveLoop = 0;
            endModalUpdates();
        }
        break;
    case MODAL_PULSE:
        dispatchModalPulse(wp, 0);
        return 0;
    case WM_TIMER:
        if (wp == MODAL_TIMER) dispatchModalPulse(0, 1);
        return 0;
    case WM_NCMOUSEMOVE:
        if (!locked) {
            showHandle = repaint = 1;
            TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE | TME_NONCLIENT, h, 0};
            TrackMouseEvent(&track);
        }
        break;
    case WM_NCMOUSELEAVE:
        showHandle = 0;
        repaint = 1;
        break;
    case WM_NCRBUTTONUP:
        if(popupGestureActive())return 0;
        if (wp == HTCAPTION && !locked) {
            POINT at = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(h, &at);
            SendMessageW(h, WM_RBUTTONUP, 0, MAKELPARAM(at.x, at.y));
            return 0;
        }
        break;
    case WM_SIZE:
        mainClickMeter=-1;
        if(dragGesture){dockCancelEdit();}
        dockMotionID=-1;
        if (adjustingSize || applyingDock || dock.anchor || wp == SIZE_MAXIMIZED) {
            repaint = 1;
            return 0;
        }
        if (!locked && wp != SIZE_MINIMIZED && LOWORD(lp) && HIWORD(lp)) {
            opt.width = round(LOWORD(lp) / dpi);
            opt.height = round(max(px(104), HIWORD(lp)) / dpi);
            if (panel) InvalidateRect(panel, NULL, FALSE);
            changed();
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *info = (MINMAXINFO *)lp;
        info->ptMinTrackSize = (POINT){px(265), px(104)};
        MONITORINFO mi = {sizeof mi};
        if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) {
            RECT a = mi.rcWork;
            info->ptMaxPosition = (POINT){a.left - mi.rcMonitor.left, a.top - mi.rcMonitor.top};
            info->ptMaxSize = (POINT){a.right - a.left, a.bottom - a.top};
        }
        return 0;
    }
    case WM_NCCALCSIZE:
        if (IsZoomed(h) && !locked) {
            RECT *clientRect = (RECT *)lp;
            MONITORINFO mi = {sizeof mi};
            if (GetMonitorInfoW(MonitorFromRect(clientRect, MONITOR_DEFAULTTONEAREST), &mi))
                IntersectRect(clientRect, clientRect, &mi.rcWork);
        }
        return 0;
    case WM_NCHITTEST: {
        if (locked) return HTTRANSPARENT;
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &p);
        int x = p.x, y = p.y, w = r.right, b = r.bottom, e = IsZoomed(h) ? 0 : dockResizeEdge();
        if (y < e) return x < e ? HTTOPLEFT : x >= w - e ? HTTOPRIGHT : HTTOP;
        if (y >= b - e) return x < e ? HTBOTTOMLEFT : x >= w - e ? HTBOTTOMRIGHT : HTBOTTOM;
        if (x < e) return HTLEFT;
        if (x >= w - e) return HTRIGHT;
        int tool = action(x, y, w);
        if (tool == QUICK_MAX) return HTMAXBUTTON;
        if (tool < 0 && captionAt(p, b)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_LBUTTONDOWN: {
        int item = action(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), r.right);
        if(dockChromeCompact&&keyboardTools&&item<0){keyboardTools=snapGrid=0;mainClickMeter=-1;repaint=1;return 0;}
        if(snapGrid&&item<0){snapGrid=0;mainClickMeter=-1;repaint=1;return 0;}
        if (item >= 0) {
            toggle(item);
            return 0;
        }
        origin = (POINT){GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        mainClickMeter=-1;mainKeyFocus=0;
        dockBeginEdit();
        dragSource = dragTarget = -1;
        dragSplit = dividerAt(origin);
        dragNode=dragSplit>=0?dockGeom.divider[dragSplit].node:-1;
        dragAxis=dragSplit>=0?dividers[dragSplit].axis:0;
        pressed = dragSplit >= 0 ? 3 : 1;
        int target=paneAt(origin);
        if(pressed==1&&target>=0&&!locked){mainClickMeter=meterList[target];mainMenuFocus=mainClickMeter;}
        SetCapture(h);
        return 0;
    }
    case WM_SETCURSOR:
        if (!locked && LOWORD(lp) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            if (action(p.x, p.y, r.right) < 0) {
                int k = dividerAt(p);
                if (k >= 0) {
                    SetCursor(LoadCursor(NULL, dividers[k].axis ? IDC_SIZENS : IDC_SIZEWE));
                    return TRUE;
                }
                if (captionAt(p, r.bottom)) {
                    SetCursor(LoadCursor(NULL, IDC_SIZEALL));
                    return TRUE;
                }
            } else {
                SetCursor(LoadCursor(NULL, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_MOUSEMOVE: {
        POINT pos = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (pressed == 3) {
            moveDivider(pos);
            return 0;
        }
        if (pressed == 1 && pointerDragged(pos)) {
            pressed = 2;mainClickMeter=-1;
            dragSource = paneAt(origin);
            dragID=dragSource>=0?meterList[dragSource]:-1;
        }
        if (pressed == 2) {
            dragTarget = paneAt(pos);
            previewDock(pos);
            SetCursor(LoadCursor(NULL, IDC_HAND));
        }
        if (!locked && !showHandle) {
            showHandle = 1;
            TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE, h, 0};
            TrackMouseEvent(&track);
        }
        repaint = 1;
        return 0;
    }
    case WM_MOUSELEAVE:
        if(dockChromeCompact)keyboardTools=0;
        showHandle = snapGrid = 0;
        repaint = 1;
        return 0;
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        mainClickMeter=-1;
        dockCancelEdit();
        pressed=0;dragSplit=dragSource=dragTarget=-1;
        if(msg==WM_CANCELMODE&&GetCapture()==h)ReleaseCapture();
        return 0;
    case WM_LBUTTONUP: {
        POINT at={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        int hit=paneAt(at);
        // A press never opens a popup. A released click does, only if the
        // same pane still owns the gesture and no drag threshold was crossed.
        int click=pressed==1&&mainClickMeter>=0&&GetCapture()==h&&!pointerDragged(at)&&
                  hit>=0&&meterList[hit]==mainClickMeter?mainClickMeter:-1;
        if(dragGesture&&pressed==2)previewDock(at);
        if(dragGesture&&pressed==3)moveDivider(at);
        if(dragGesture&&dragPlanValid)dockAccept(&dragPlan,pressed==2?dragID:-1);
        dockCancelEdit();
        mainClickMeter=-1;pressed=0;dragSource=dragTarget=dragSplit=-1;
        if(GetCapture()==h)ReleaseCapture();
        if(click>=0&&!locked){ClientToScreen(h,&at);meterMenuAt(click,h,at,1);}
        return 0;
    }
    case WM_RBUTTONUP: {
        POINT at={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ClientToScreen(h,&at);
        contextMeterMenu(h,MAKELPARAM(at.x,at.y));
        return 0;
    }
    case WM_PAINT:
        repaint = 1;
        ValidateRect(h, NULL);
        return 0;
    case WM_SYSKEYDOWN:
        if((wp==VK_SPACE||wp==VK_F10)&&popupGestureActive())return 0;
        break;
    case WM_KEYDOWN:
        if (!(lp & (1 << 30))) {
            if(wp==VK_APPS||(wp==VK_F10&&GetKeyState(VK_SHIFT)<0)){
                if(popupGestureActive())return 0;
                mainKeyFocus=1;contextMeterMenu(h,MAKELPARAM(-1,-1));return 0;
            }
            if(keyboardTools&&(wp==VK_RETURN||wp==VK_LEFT||wp==VK_RIGHT||wp==VK_UP||wp==VK_DOWN)){
                if(wp==VK_RETURN&&popupGestureActive())return 0;
                mainKeyFocus=1;
                if(wp==VK_RETURN){
                    POINT at;int id=windowMenuAnchor(h,MAKELPARAM(-1,-1),&at);
                    if(id>=0&&!locked)meterMenuAt(id,h,at,1);
                } else {
                    int i=0,id=focusMeterID();while(i<meterCount&&meterList[i]!=id)i++;
                    mainMenuFocus=meterList[(i+meterCount+((wp==VK_LEFT||wp==VK_UP)?-1:1))%max(1,meterCount)];
                }
                repaint=1;return 0;
            }
            if (wp == VK_SPACE) toggle(3);
            if (wp == 'P') toggle(2);
            if (wp == 'H') toggle(4);
            if (wp == 'S') toggle(5);
            if (wp == 'F') fitMonitor();
            if (wp == 'L') toggle(QUICK_LAYOUT);
            if (wp == 'D') setLock(!locked);
            if (wp >= '1' && wp < '1' + MODE_COUNT) shortcutMode(wp - '1');
            if (wp == VK_TAB) {
                keyboardTools = !keyboardTools;mainKeyFocus=keyboardTools;
                repaint = 1;
            }
            if (wp == VK_ESCAPE) {
                dockCancelEdit();mainClickMeter=-1;mainKeyFocus=0;pressed=0;dragSplit=dragSource=dragTarget=-1;
                if(GetCapture()==h)ReleaseCapture();
                keyboardTools = snapGrid = 0;
                repaint = 1;
            }
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
#ifdef COMPACT_DESKTOP_FIXTURE
    case WM_CLOSE:
        if(desktopDeferExit())return 0;
        break;
#endif
    case WM_DESTROY:
        stopModalUpdates();
#ifdef COMPACT_DESKTOP_FIXTURE
        desktopShutdown();
#else
        clearDesktopRegions();
#endif
        Shell_NotifyIconW(NIM_DELETE, &tray);
        finishSave(1);
        saveSettings();
        finishSave(1);
        quit = 1;
        return 0;
    }
    return modalDefaultProc(h, msg, wp, lp);
}
static void releaseCanvas(void);
static void releaseChrome(void);
static __declspec(noinline) int start(size_t length) {
#ifdef COMPACT_DESKTOP_FIXTURE
    if(deRendererMode())return 0;
#endif
    HWND other = FindWindowW(L"CompactFFT", L"Compact | Desktop Spectrum");
    if (other) {
        DWORD pid;
        GetWindowThreadProcessId(other, &pid);
        AllowSetForegroundWindow(pid);
        PostMessageW(other, WM_APP + 2, 0, 0);
        return 0;
    }
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) SetProcessDPIAware();
    QueryPerformanceFrequency(&frequency);
    readMotionPreference();
    frameTimer = CreateWaitableTimerExW(NULL, NULL, 2, TIMER_ALL_ACCESS);
    dpi = GetDpiForSystem() / 96.0;
    loadSettings();
    fonts();
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) return 0;
    static WCHAR saved[2048];
    if (GetPrivateProfileStructW(L"Compact", L"media1", saved, sizeof saved, ini)) {
        saved[2047] = 0;
        if (!loadMedia(saved)) lstrcpynW(background, saved, 2048);
    }
    traceFrames = (int)(length / 2);
    ring = calloc(length, sizeof(double));
    trace = calloc(length, sizeof(double));
    if (!ring || !trace) return 0;
    longRing = calloc(LONG_TRACE_CAPACITY * 2, sizeof(double));
    longTrace = calloc(LONG_TRACE_CAPACITY * 2, sizeof(double));
    // If the optional history cannot be allocated, keep the existing short
    // trace available. Settings reports the resulting effective span.
    if (!longRing || !longTrace) {
        free(longRing);
        free(longTrace);
        longRing = longTrace = NULL;
    }
    WNDCLASSW wc = {0};
    wc.style = CS_DBLCLKS;
    wc.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101));
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"CompactFFT";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&wc);
    RECT a;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0);
    POINT center;
    if (restoreLock && GetPrivateProfileStructW(L"Compact", L"monitor", &center, sizeof center, ini)) {
        MONITORINFO mi = {sizeof mi};
        if (GetMonitorInfoW(MonitorFromPoint(center, MONITOR_DEFAULTTOPRIMARY), &mi)) a = mi.rcWork;
    }
    int w = min(round(opt.width * dpi), a.right - a.left), h = min(round(opt.height * dpi), a.bottom - a.top);
    window = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_LAYERED, wc.lpszClassName, L"Compact | Desktop Spectrum",
                             WS_OVERLAPPEDWINDOW, a.left + (a.right - a.left - w) / 2,
                             min(a.top + px(54), a.bottom - h), w, h, NULL, NULL, wc.hInstance, NULL);
    if (!window) return 0;
    appearance();
    if (pin) SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    taskCreated = RegisterWindowMessageW(L"TaskbarCreated");
    trayAdd();
    if (dock.anchor)
        snapTo(dock.anchor, -1);
    else if (*dock.device && !restoreLock) {
        Screens s = screens();
        snapTo(FREE, s.current);
    }
#ifdef COMPACT_DESKTOP_FIXTURE
    desktopRestoreSavedRequest();
#else
    if (restoreLock) setLock(1);
#endif
    flowOpen();
    return 1;
}
// Yield to capture/render even if input continuously replenishes the queue.
static void pumpInput(void) {
    MSG m;
    if (!PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) return;
    LARGE_INTEGER begin, now;
    QueryPerformanceCounter(&begin);
    for (unsigned count = 0; ; count++) {
        if (m.message == WM_QUIT) {
            quit = 1;
            break;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
        QueryPerformanceCounter(&now);
        if (quit || count >= 31 || now.QuadPart - begin.QuadPart >= frequency.QuadPart / 500 ||
            !PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) break;
    }
}
int meter_read(double *audio, size_t n) {
    if (!window && !start(n)) return -1;
    do {
        if (panelMoving && panel && IsWindowVisible(panel)) InvalidateRect(panel, NULL, FALSE);
        pumpInput();
        if (quit) {
            stopModalUpdates();
            flowClose();
            disconnect();
            if (list) IMMDeviceEnumerator_Release(list);
            if (frameTimer) CloseHandle(frameTimer);
            releaseCanvas();
            releaseChrome();
            free(trace);
            free(ring);
            free(longTrace);
            free(longRing);
            DeleteObject(ui);
            DeleteObject(axis);
            DeleteObject(mono);
            DeleteObject(barFont);
            disposeMedia(&media);
            if (gdip) GdiplusShutdown(gdip);
            if (mfReady) MFShutdown();
            CoUninitialize();
            return -1;
        }
        finishSave(0);
        if (dirty && !writer && GetTickCount64() >= saveAt) {
            saveSettings();
            if (panel) InvalidateRect(panel, NULL, FALSE);
        }
        updateDesktop();
#ifndef COMPACT_DESKTOP_FIXTURE
        updateDeskTools();
#endif
        FLOW("read", 0, paused);
        pollAudio(n);
#ifdef COMPACT_DESKTOP_FIXTURE
        if (!locked&&IsIconic(window)) Sleep(panelMoving ? 8 : 75);
    } while (!locked&&IsIconic(window));
#else
        if (IsIconic(window))
            Sleep(panelMoving ? 8 : 75);
        else if (locked && covered)
            Sleep(panelMoving ? 8 : 30);
    } while (IsIconic(window) || (locked && covered));
#endif
    QueryPerformanceCounter(&started);
    selectMeters();

    // A custom caption alternates between client and non-client tracking.
    // Check the actual position, including transparent pixels, before painting.
    if (!locked) {
        POINT p;
        RECT r;
        if (GetCursorPos(&p) && ScreenToClient(window, &p) && GetClientRect(window, &r)) {
            int inside = PtInRect(&r, p);
            if (!inside) snapGrid = 0;
            if (showHandle != inside) {
                showHandle = inside;
                repaint = 1;
            }
        }
    }
    expanded = !locked && (keyboardTools || showHandle);
    // Long trace may still have visible history after the short FFT ring has
    // fallen silent. Publish its final zero frame independently of that gate.
    if (!paused && showing(LONG_TRACE) && snapshotLongTrace()) repaint = 1;
    // Transform one zero block on silence, then keep the last FFT until audio resumes.
    if (paused || (!modalRefresh && ((silent && wasSilent) || (!silent && !received)))) return 0;
    modalRefresh = 0;
    wasSilent = silent;
    // Only FFT and instantaneous views need a contiguous sample buffer.
    int fft = showing(SPECTRUM) || showing(SPECTROGRAM) || showing(WAVEFORM);
    int waveform = showing(STEREO) || showing(SCOPE) || showing(LONG_TRACE);
    if (fft) copyRing(audio, n);
    if (waveform) snapshotTrace(fft ? audio : NULL, n);
    if (!fft) repaint = 1;
    return fft ? rate : 0;
}

#define GRAPH_BG (opt.light ? BG : RGB(10, 10, 10))
#define BG (opt.light ? RGB(249, 249, 249) : RGB(18, 18, 18))
#define GREEN (opt.light ? RGB(0, 114, 79) : RGB(107, 238, 206))
static HDC dc, canvas;
static HBITMAP surface;
static int canvasWidth, canvasHeight;
static void releaseCanvas(void) {
    if (canvas) DeleteDC(canvas);
    if (surface) DeleteObject(surface);
    canvas = NULL;
    surface = NULL;
}
static void waitFrame(DWORD ms) {
    MsgWaitForMultipleObjectsEx(0, NULL, ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
}
static void box(int x, int y, int w, int h, COLORREF col) {
    RECT r = {x, y, x + w, y + h};
    SetDCBrushColor(dc, col);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
}
static void label(int x, int y, HFONT f, COLORREF col, const char *s, int align) {
    SelectObject(dc, f);
    SetTextColor(dc, col);
    SetTextAlign(dc, align | TA_TOP);
    TextOutA(dc, x, y, s, (int)strlen(s));
}
static void stroke(POINT *points, int n, COLORREF c, int thickness) {
    HPEN pen = CreatePen(PS_SOLID, thickness, c);
    HGDIOBJ old = SelectObject(dc, pen);
    Polyline(dc, points, n);
    SelectObject(dc, old);
    DeleteObject(pen);
}

static void pill(int x, int y, int w, int h, COLORREF color) {
    HGDIOBJ brush = SelectObject(dc, GetStockObject(DC_BRUSH));
    HGDIOBJ pen = SelectObject(dc, GetStockObject(NULL_PEN));
    SetDCBrushColor(dc, color);
    RoundRect(dc, x, y, x + w + 1, y + h + 1, h, h);
    SelectObject(dc, pen);
    SelectObject(dc, brush);
}
#include "chrome.h"
static void releaseChrome(void) {
    releaseLayer(&panelLayer);
    releaseLayer(&barLayer);
    releaseLayer(&cornerLayer);
}
#include "quick.h"

void meter_draw(const double *db, size_t n, int fresh) {
    RECT rect;
#ifdef COMPACT_DESKTOP_MOCK_TEST
    if(locked&&desktopLink.s)rect=(RECT){0,0,(LONG)desktopLink.s->w,(LONG)desktopLink.s->h};
    else
#endif
    GetClientRect(window, &rect);
    int w = rect.right, h = rect.bottom;
    if (w < 100 || h < 70) {
        if (!modalFrame) Sleep(30);
        return;
    }
    arrange(w,h);
    static int moving = 1, prevRate = -1;
    static ULONGLONG tail;
    if (fresh || (!silent && !paused && received)) {
        int holdMs = showing(WAVEFORM) ? 5400 : 410;
        if (showing(SPECTROGRAM)) holdMs = max(holdMs, 640 * style.heatSpeed + 120);
        if (showing(LEVELS))
            holdMs = max(holdMs, max(style.rmsTime, dynamics.peakMs) + 120000 / dynamics.decayDb + 120);
        tail = GetTickCount64() + holdMs;
    }
    int scrolling = (mode || meterCount > 1 || opt.meters) && !paused && GetTickCount64() < tail;
    advanceMedia();
    // Use the one existing transform in normal and modal presentation.
    // Track only new history blocks; no work on a frozen display.
    if (!paused) {
        if (showing(WAVEFORM) && waveBassApplicable()) {
            if (fresh) stampBass(&audioHistory, db, n, rate);
            else if (silent) stampBass(&audioHistory, NULL, n, rate);
        } else if (bassState.marked != audioHistory.total || bassState.rate != audioHistory.rate ||
                   bassState.referenceValid)
            suspendBass(&audioHistory);
    }
    if (!scrolling && !fresh && !moving && !repaint && prevRate == rate) {
        if (!modalFrame) waitFrame(paused && !panelMoving ? 60 : 8);
        return;
    }
    prevRate = rate;
    repaint = 0;
    moving = 0;
    HDC screen = GetDC(window);
    if (!canvas || canvasWidth != w || canvasHeight != h) {
        releaseCanvas();
        canvas = CreateCompatibleDC(screen);
        BITMAPINFO info = {0};
        info.bmiHeader = (BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        surface = CreateDIBSection(screen, &info, DIB_RGB_COLORS, (void **)&plot.data, NULL, 0);
        plot.stride = w;
        if (!canvas || !surface) {
            releaseCanvas();
            ReleaseDC(window, screen);
            repaint = 1;
            if (!modalFrame) Sleep(50);
            return;
        }
        SelectObject(canvas, surface);
        SetBkMode(canvas, TRANSPARENT);
        canvasWidth = w;
        canvasHeight = h;
    }
    dc = canvas;
    POINT mouse = {-1, -1};
    if (expanded || showHandle) {
        GetCursorPos(&mouse);
        ScreenToClient(window, &mouse);
    }
    hover = action(mouse.x, mouse.y, w);
    int graph = h;
    int showInfo = expanded && meterCount == 1 && mode == SPECTRUM && opt.info;
    int l = locked ? 0 : px(6), r = w - l;
    int t = locked ? 0 : px(6);
    int b = graph - t, width = r - l, height = b - t;
    char s[128];
    box(0, 0, w, h, locked ? RGB(1, 2, 3) : GRAPH_BG);

    if (rate && !paused) displayRate = rate;
    if (!displayRate) displayRate = 48000;
    if (fresh && showing(WAVEFORM)) stampFrequency(&audioHistory, dominantHz(db, n, displayRate));
    double recent = display.live || showing(LEVELS) ? averagePeak(&audioHistory) : 0;
    frameTime = clockMs();
    updateLiveLevel(display.live ? recent : 0);
    updateLevelFocus(recent);
    double lo = opt.low, hi = opt.high, ratio = hi / lo;
    if (showInfo) {
        topDb = -120;
        for (int k = bin(lo, n); (rate || paused) && k < (int)n && k <= bin(hi, n) && lo < displayRate / 2.;
             k++) {
            if (db[k] > topDb) {
                topDb = db[k];
                double offset = 0;
                if (k + 1 < (int)n) {
                    double d = db[k - 1] - 2 * db[k] + db[k + 1];
                    if (d < 0) offset = 0.5 * (db[k - 1] - db[k + 1]) / d;
                }
                topHz = fmin(hi, fmax(lo, (k + fmin(0.5, fmax(-0.5, offset))) * displayRate / (2 * n)));
            }
        }
    }
    int active = topDb > -119.99 && topDb >= opt.gate;
    int inspect = showInfo && mouse.x >= l && mouse.x < r && mouse.y >= t && mouse.y <= b;
    if (showInfo) {
        if (inspect) {
            double f = lo * pow(ratio, (mouse.x - l) / (double)width);
            if (f >= displayRate / 2. || (!paused && !rate))
                sprintf(s, "Cursor   %.0f Hz    -- dBFS", f);
            else
                sprintf(s, "Cursor   %.0f Hz    %.1f dBFS", f, db[bin(f, n)]);
        } else if (active)
            sprintf(s, "Peak   %.0f Hz    %.1f dBFS", topHz, topDb);
        else
            strcpy(s, "Peak   -- Hz    -- dBFS");
    }
    if (opt.clear && !locked)
        box(meterCount > 1 ? 0 : l, t, meterCount > 1 ? w : width, height, RGB(1, 2, 3));
    int painted=paintMedia(dc,l,t,width,height);
    COLORREF grid = opt.light ? RGB(228, 232, 239) : RGB(29, 29, 29);
    GdiFlush();
    plotColorKey=locked||opt.clear;
    monoFrameActive=1;
    int wholeAlpha=locked?style.desktopOpacity:opt.opacity;
    E2Backdrop backdrop=plotColorKey||wholeAlpha<100?E2_UNKNOWN:painted?E2_SAMPLE_KNOWN:E2_THEME_ONLY;
    // Sample the complete pre-meter canvas before any stroke, grid or label.
    for(int id=0;id<MODE_COUNT;id++)if((id==STEREO||id==SCOPE||id==LEVELS)&&!showing(id))monoDisable(id);
    for(int idx=0;idx<meterCount;idx++)if(meterList[idx]==STEREO||meterList[idx]==SCOPE||meterList[idx]==LEVELS){
        RECT q=nativePlotRect(idx,w);
        monoPrepare(meterList[idx],q.left,q.top,q.right-q.left,q.bottom-q.top,backdrop,
                    mediaIdentity,mediaFrameVersion,backgroundDarkness,backgroundOpacity,wholeAlpha);
    }
    for (int idx = 0; idx < meterCount; idx++) {
        RECT cell = panes[idx];
        int x = cell.left, y = cell.top, x2 = cell.right, y2 = cell.bottom;
        int col = x > 0, row = y > 0;
        RECT p=nativePlotRect(idx,w);
        int ax=p.left,ay=p.top,aw=p.right-p.left,ah=p.bottom-p.top;
        activePaint = meterList[idx];
        plot.left = x;
        plot.top = y;
        plot.right = x2;
        plot.bottom = y2;
        plot.captions = 0;
        if (aw > 0 && ah > 0) {
            if (meterList[idx] == SPECTRUM)
                moving |= drawSpectrum(ax, ay, aw, ah, db, n, grid);
            else
                otherView(meterList[idx], ax, ay, aw, ah, db, n, grid);
        }
        // Separators remain visible even in a squeezed cell with no spare
        // margin. Paint them last so a graph cannot cover the drag boundary.
        if (col) plotBox(x, y, 1, y2 - y, grid);
        if (row) plotBox(x, y, x2 - x, 1, grid);
        activePaint = MODE_COUNT;
        if (plot.captions) {
            int state = SaveDC(dc);
            IntersectClipRect(dc, x, plot.top, x2, y2);
            for (int j = 0; j < plot.captions; j++) {
                Caption *a = &plot.labels[j];
                int align=a->align==CENTER_TEXT?TA_CENTER:a->align==END_TEXT?TA_RIGHT:TA_LEFT;
                HFONT font=a->small?axis:mono;
                COLORREF ink=a->color;
                MonoTiles *actual=&monoTiles[LEVELS];
                if(meterList[idx]==LEVELS&&actual->enabled){
                    const E2Choice *choice=monoChoiceAt(actual,a->x,a->y);
                    ink=rgb8(choice->core.r,choice->core.g,choice->core.b);
                    if(choice->draw_halo||choice->worst_solid<4.5){
                        COLORREF outline=rgb8(choice->halo.r,choice->halo.g,choice->halo.b);
                        label(a->x-1,a->y,font,outline,a->text,align);label(a->x+1,a->y,font,outline,a->text,align);
                        label(a->x,a->y-1,font,outline,a->text,align);label(a->x,a->y+1,font,outline,a->text,align);
                    }
                }
                label(a->x,a->y,font,ink,a->text,align);
            }
            RestoreDC(dc, state);
            GdiFlush();
        }
    }
    monoFrameActive=0;plotColorKey=0;
    resetGraph = 0;
    if (inspect) box(mouse.x, t, 1, height, WHITE);
    if (showInfo) {
        pill(px(9), px(42), px(226), px(24), BG);
        centeredText(px(20), px(54), mono, inspect ? WHITE : active ? GREEN : DIM, s, TA_LEFT);
    }
    if(pressed==2&&dragGesture){
        // Mark the actual outer threshold only during a dock gesture. The
        // same root/pane band functions decide the target in dt_pick_drop.
        // Leave corners clear: their nearest-edge choice is normalized.
        DTRect a=dockGeom.area;
        int ex=dt_root_band(dt_w(a),dockScale()),ey=dt_root_band(dt_h(a),dockScale());
        if(dockGeom.fit!=DT_REFLOW&&dt_w(a)>2*ex&&dt_h(a)>2*ey){
            int k=max(1,px(1));
            if(ex>0){
                box(a.l+ex-1,a.t+ey,k,dt_h(a)-2*ey,dragPlanValid&&dragZone==DT_ROOT_LEFT?GREEN:DIM);
                box(a.r-ex,a.t+ey,k,dt_h(a)-2*ey,dragPlanValid&&dragZone==DT_ROOT_RIGHT?GREEN:DIM);
            }
            if(ey>0){
                box(a.l+ex,a.t+ey-1,dt_w(a)-2*ex,k,dragPlanValid&&dragZone==DT_ROOT_TOP?GREEN:DIM);
                box(a.l+ex,a.b-ey,dt_w(a)-2*ex,k,dragPlanValid&&dragZone==DT_ROOT_BOTTOM?GREEN:DIM);
            }
        }
        if(dragPlanValid){
            if(dragZone>=DT_ZONE_LEFT&&dragZone<=DT_ZONE_BOTTOM&&dragIntent.target>=0){
                DTRect r=dockGeom.pane[dragIntent.target];
                int x=dt_pane_band(dt_w(r),dockScale()),y=dt_pane_band(dt_h(r),dockScale()),k=max(1,px(1));
                if(x>0&&dt_h(r)>2*y&&(dragZone==DT_ZONE_LEFT||dragZone==DT_ZONE_RIGHT))
                    box(dragZone==DT_ZONE_LEFT?r.l+x-1:r.r-x,r.t+y,k,dt_h(r)-2*y,GREEN);
                if(y>0&&dt_w(r)>2*x&&(dragZone==DT_ZONE_TOP||dragZone==DT_ZONE_BOTTOM))
                    box(r.l+x,dragZone==DT_ZONE_TOP?r.t+y-1:r.b-y,dt_w(r)-2*x,k,GREEN);
            }
            // Show the exact outcome for every affected pane, not just a target cell.
            for(int i=0;i<dragPlan.geom.count;i++){
                int id=dragPlan.geom.order[i];
                DTRect q=dragPlan.geom.pane[id];
                if(dt_same_rect(q,dockGeom.pane[id]))continue;
                COLORREF ink=id==dragID?GREEN:DIM;
                int k=max(1,px(id==dragID?2:1));
                box(q.l,q.t,dt_w(q),k,ink);box(q.l,q.b-k,dt_w(q),k,ink);
                box(q.l,q.t,k,dt_h(q),ink);box(q.r-k,q.t,k,dt_h(q),ink);
            }
            DTRect q=dragPlan.geom.pane[dragID];
            int x=(q.l+q.r)/2,y=(q.t+q.b)/2;
            int labelWidth=min(px(144),w-px(10));
            x=max(labelWidth/2+px(2),min(w-labelWidth/2-px(2),x));
            y=max(px(15),min(h-px(15),y));
            pill(x-labelWidth/2,y-px(13),labelWidth,px(26),BG);
            const char *verb=dragZone==DT_ZONE_CENTER?"Swap":dragZone==DT_SEAM?"Insert":"Dock";
            char preview[64];snprintf(preview,sizeof preview,"%s %s",verb,modes[dragID]);
            centeredText(x,y,ui,WHITE,preview,TA_CENTER);
        } else if(dragRejected){
            pill(w/2-px(65),h/2-px(13),px(130),px(26),BG);
            centeredText(w/2,h/2,ui,WHITE,"Cannot dock here",TA_CENTER);
        }
    }
    // Brief moving focus outline after a committed dock/swap. Graph/hit
    // geometry takes its final non-overlapping position immediately.
    if(dockMotionID>=0){
        double t=(GetTickCount64()-dockMotionAt)/155.;
        if(!uiMotion||t>=1||locked) dockMotionID=-1;
        else {
            double k=1-(1-t)*(1-t)*(1-t);
            for(int id=0;id<MODE_COUNT;id++)if(dockMotionMask&(1u<<id)){
                RECT from=dockMotionFrom[id],to=dockMotionTo[id];
                RECT a={round(from.left+(to.left-from.left)*k),round(from.top+(to.top-from.top)*k),
                        round(from.right+(to.right-from.right)*k),round(from.bottom+(to.bottom-from.bottom)*k)};
                COLORREF ink=id==dockMotionID?GREEN:DIM;
                box(a.left,a.top,a.right-a.left,px(1),ink);
                box(a.left,a.bottom-px(1),a.right-a.left,px(1),ink);
                box(a.left,a.top,px(1),a.bottom-a.top,ink);
                box(a.right-px(1),a.top,px(1),a.bottom-a.top,ink);
            }
            moving=1;
        }
    }
    if (!locked && showHandle) {
        int k = dragSplit >= 0 ? dragSplit : dividerAt(mouse);
        if (k >= 0 && k < dividerCount) {
            Divider d = dividers[k];
            RECT a = d.strip;
            if (d.axis)
                box(a.left, (a.top + a.bottom) / 2, a.right - a.left, 2, GREEN);
            else
                box((a.left + a.right) / 2, a.top, 2, a.bottom - a.top, GREEN);
        }
    }
    int pointed = paneAt(mouse);
    hoverMeter = keyboardTools&&mainKeyFocus?focusMeterID():pointed>=0?meterList[pointed]:keyboardTools&&meterCount?focusMeterID():-1;
    if(keyboardTools&&mainKeyFocus&&!locked&&(unsigned)hoverMeter<MODE_COUNT){
        DTRect p=dockGeom.pane[hoverMeter];
        if(dt_valid_rect(p)){
            box(p.l,p.t,dt_w(p),1,GREEN);box(p.l,p.b-1,dt_w(p),1,GREEN);
            box(p.l,p.t,1,dt_h(p),GREEN);box(p.r-1,p.t,1,dt_h(p),GREEN);
        }
    }
    drawToolbar(w, h);
#ifdef COMPACT_DESKTOP_FIXTURE
    if(desktopNoticeUntil){
        // Transient status, not a new permanent control or layout region.
        int tw=min(w-px(12),px(250)),th=px(29),x=(w-tw)/2,y=max(0,h-th-px(6));
        if(tw>0){
            pill(x,y,tw,th,BG);
            RECT hint={x+px(4),y,x+tw-px(4),y+th};
            SelectObject(dc,ui);SetTextAlign(dc,TA_LEFT);SetTextColor(dc,WHITE);
            DrawTextA(dc,"Desktop safety unverified",-1,&hint,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        }
    }
#endif
    RECT visible;
#ifdef COMPACT_DESKTOP_MOCK_TEST
    if(locked&&desktopLink.s){GdiFlush();dePublish(&desktopLink,plot.data,w,h);}
    else
#endif
    if (GetClipBox(screen, &visible) != NULLREGION)
        BitBlt(screen, visible.left, visible.top, visible.right - visible.left, visible.bottom - visible.top,
               dc, visible.left, visible.top, SRCCOPY);
    SelectObject(dc, GetStockObject(SYSTEM_FONT));
    ReleaseDC(window, screen);
    FLOW("draw", w, h);
    if (modalFrame) return;
    if (paused && !panelMoving && !repaint)
        waitFrame(60);
    else
        pace();
}
// Win32 dispatches move/resize and popup menus inside DefWindowProc.
// Reuse the same Blood transform with independent scratch space on this thread.
#ifndef COMPACT_UI_TEST
extern void meter_analyze(const double *, size_t, const double *, size_t, double *, size_t, double *, size_t,
                          double *, size_t);
#endif
static void pumpModalAudio(void) {
#ifndef COMPACT_UI_TEST
    enum { N = 8192 };
    static double hann[N], re[N], im[N], db[N / 2];
    static unsigned snapshotGeneration;
    static int traceValid, fftValid, previousSilence, previousRate;
    if (!ring || traceFrames != N || quit) return;
    modalFrame = 1;
    FLOW("modal_read", modalDepth, paused);
#ifdef COMPACT_DESKTOP_FIXTURE
    updateDesktop();pollAudio(2 * N);
    if (paused || (!locked&&IsIconic(window))) {
#else
    pollAudio(2 * N);
    if (paused || IsIconic(window) || (locked && covered)) {
#endif
        traceValid = fftValid = 0;
        modalFrame = 0;
        return;
    }
    selectMeters();
    expanded = !locked && (keyboardTools || showHandle);
    int fft = showing(SPECTRUM) || showing(SPECTROGRAM) || showing(WAVEFORM);
    // Separate ordered sample validity from FFT validity and sample time.
    // A stable all-zero ring does not need a 128 KiB copy each pulse, even
    // when no FFT meter is selected. A newly arrived silent packet still
    // advances the snapshot clock: its ordered values are already identical.
    int changedSignal = !traceValid || snapshotGeneration != modalGeneration ||
                        previousRate != rate || previousSilence != silent ||
                        (!silent && (received || traceEnd != captureEnd));
    if (changedSignal) {
        snapshotTrace(NULL, 2 * N);
        FLOW("modal_snapshot", traceEnd, silent);
    } else if (silent && traceEnd != captureEnd) {
        traceEnd = captureEnd;
        FLOW("modal_snapshot_clock", traceEnd, silent);
    }
    if (showing(LONG_TRACE) && snapshotLongTrace()) repaint = 1;
    int fresh = fft && (!fftValid || changedSignal);
    if (fresh) {
        if (!hann[1])
            for (int i = 0; i < N; i++)
                hann[i] = .5 - .5 * cos(6.283185307179586 * i / N);
        meter_analyze(hann, N, trace, 2 * N, re, N, im, N, db, N / 2);
    }
    traceValid = 1;
    fftValid = fft;
    snapshotGeneration = modalGeneration;
    previousSilence = silent;
    previousRate = rate;
    meter_draw(db, N / 2, fresh ? rate : 0);
    modalFrame = 0;
#endif
}
#include "settings.h"
