// Native modal loops can block the outer read loop before WM_ENTERSIZEMOVE.
// A heartbeat exists only during those loops. Its worker posts a coalesced
// message; all capture, FFT, GDI and app state remain on the window thread.
enum { MODAL_PULSE = WM_APP + 4, MODAL_TIMER = 42 };
static unsigned modalDepth;
static int modalFrame, modalRefresh;
static unsigned modalGeneration;
static volatile LONG modalPending;
static HANDLE modalStop, modalTimer, modalThread;
static int modalFallback;
static ULONGLONG modalLastPulse;
static HWND modalTarget;
static void pumpModalAudio(void);
static DWORD WINAPI modalHeartbeat(void *unused) {
    (void)unused;
    HANDLE signals[] = {modalStop, modalTimer};
    while (WaitForMultipleObjects(2, signals, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        if (!InterlockedExchange(&modalPending, 1) &&
            !PostMessageW(modalTarget, MODAL_PULSE, modalGeneration, 0))
            InterlockedExchange(&modalPending, 0);
    }
    return 0;
}
static void stopModalUpdates(void) {
    if (modalFallback) KillTimer(modalTarget, MODAL_TIMER);
    if (modalThread) {
        SetEvent(modalStop);
        WaitForSingleObject(modalThread, INFINITE);
        CloseHandle(modalThread);
    }
    if (modalTimer) CloseHandle(modalTimer);
    if (modalStop) CloseHandle(modalStop);
    modalThread = modalTimer = modalStop = NULL;
    modalFallback = 0;
    InterlockedExchange(&modalPending, 0);
    modalTarget = NULL;
    modalDepth = 0;
}
static void beginModalUpdates(void) {
    if (!window || quit) return;
    if (!modalDepth) ++modalGeneration;
    FLOW("modal_enter", modalDepth + 1, modalGeneration);
    if (modalDepth++) return;
    modalTarget = window;
    // Reuse the current monitor's pacing target; 120 Hz is the startup fallback.
    LONG period = (LONG)round(displayPeriod > 0 ? displayPeriod : 1000. / 120);
    period = max(4, min(17, period));
    LARGE_INTEGER due;
    due.QuadPart = -10000LL * period;
    modalStop = CreateEventW(NULL, TRUE, FALSE, NULL);
    modalTimer = CreateWaitableTimerExW(NULL, NULL, 2, TIMER_ALL_ACCESS);
    if (!modalTimer) modalTimer = CreateWaitableTimerW(NULL, FALSE, NULL);
    if (modalStop && modalTimer && SetWaitableTimer(modalTimer, &due, period, NULL, NULL, FALSE))
        modalThread = CreateThread(NULL, 0, modalHeartbeat, NULL, 0, NULL);
    if (!modalThread) {
        if (modalTimer) CloseHandle(modalTimer);
        if (modalStop) CloseHandle(modalStop);
        modalTimer = modalStop = NULL;
    }
    // Some system loops suppress posted messages. Keep the original low-rate
    // WM_TIMER as a watchdog, without rendering twice while pulses arrive.
    modalLastPulse = GetTickCount64();
    modalFallback = SetTimer(modalTarget, MODAL_TIMER, 16, NULL) != 0;
    FLOW("modal_scheduler", period, modalThread ? 1 : modalFallback ? 2 : 0);
}
static void endModalUpdates(void) {
    if (!modalDepth) return;
    FLOW("modal_leave", modalDepth - 1, modalGeneration);
    if (--modalDepth) return;
    stopModalUpdates();
    modalRefresh = repaint = 1;
}
static void dispatchModalPulse(WPARAM token, int fallback) {
    if (!modalDepth || !modalTarget ||
        (fallback ? !modalFallback : token != modalGeneration || !modalThread)) return;
    if (modalFrame) {
        // The message has already been consumed by a nested native dispatch
        // during a watchdog frame. Release this generation's coalescing gate
        // so the worker can post again; never enter the renderer twice.
        if (!fallback) {
            FLOW("modal_reentry", modalDepth, modalGeneration);
            InterlockedExchange(&modalPending, 0);
        }
        return;
    }
    ULONGLONG now = GetTickCount64();
    if (fallback && modalThread && now - modalLastPulse < 35) return;
    modalLastPulse = now;
    FLOW(fallback ? "modal_watchdog" : "modal_pulse", modalDepth, modalGeneration);
    pumpModalAudio();
    if (!fallback && token == modalGeneration) InterlockedExchange(&modalPending, 0);
}
// The same default-procedure boundary applies to main and Settings windows.
// Native caption processing can wait for the drag threshold; native system
// menus can be entered via mouse or Alt+Space before menu notifications.
static int nativeModalMessage(UINT msg, WPARAM wp) {
    UINT command = wp & 0xfff0;
    return (msg == WM_NCLBUTTONDOWN && (wp == HTCAPTION || wp == HTSYSMENU ||
             (wp >= HTLEFT && wp <= HTBOTTOMRIGHT) || wp == HTCLOSE ||
             wp == HTMINBUTTON || wp == HTMAXBUTTON || wp == HTHELP)) ||
           ((msg == WM_NCRBUTTONDOWN || msg == WM_NCRBUTTONUP) &&
             (wp == HTCAPTION || wp == HTSYSMENU)) ||
           (msg == WM_SYSKEYDOWN && wp == VK_SPACE) ||
           (msg == WM_SYSCOMMAND && (command == SC_MOVE || command == SC_SIZE ||
             command == SC_KEYMENU || command == SC_MOUSEMENU));
}
static LRESULT modalDefaultProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (!nativeModalMessage(msg, wp)) return DefWindowProcW(h, msg, wp, lp);
    FLOW("native_begin", msg, wp);
    beginModalUpdates();
    LRESULT result = DefWindowProcW(h, msg, wp, lp);
    endModalUpdates();
    FLOW("native_end", msg, wp);
    return result;
}
// Explicit wrappers also cover TPM_NONOTIFY and dialog-owned modal loops.
static int modalPopup(HMENU menu, UINT flags, int x, int y, int reserved, HWND owner, const RECT *rect) {
    beginModalUpdates();
    int cmd = TrackPopupMenu(menu, flags, x, y, reserved, owner, rect);
    endModalUpdates();
    return cmd;
}
static int modalMessageBox(HWND owner, LPCWSTR text, LPCWSTR title, UINT type) {
    beginModalUpdates();
    int result = MessageBoxW(owner, text, title, type);
    endModalUpdates();
    return result;
}
static int modalOpenFile(OPENFILENAMEW *ofn) {
    beginModalUpdates();
    int result = GetOpenFileNameW(ofn);
    endModalUpdates();
    return result;
}
