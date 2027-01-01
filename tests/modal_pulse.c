// Hidden lifecycle test: no shown windows, real capture, input injection or profile writes.
#define COMPACT_UI_TEST
#include "../windows.c"
#include <assert.h>
enum { TEST_EVENT = WM_APP + 5 };
static int hits;
static LRESULT CALLBACK testProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == TEST_EVENT) { hits++; return 0; }
    if (m == MODAL_PULSE || m == WM_TIMER) return proc(h, m, w, l);
    return DefWindowProcW(h, m, w, l);
}
static int waitPulse(MSG *m) {
    ULONGLONG end = GetTickCount64() + 1000;
    do {
        if (PeekMessageW(m, window, MODAL_PULSE, MODAL_PULSE, PM_REMOVE)) return 1;
        MsgWaitForMultipleObjectsEx(0, NULL, 20, QS_POSTMESSAGE, MWMO_INPUTAVAILABLE);
    } while (GetTickCount64() < end);
    return 0;
}
int main(int argc, char **argv) {
    QueryPerformanceFrequency(&frequency);
    WNDCLASSW wc = {.lpfnWndProc = testProc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"CompactFlowTest"};
    assert(RegisterClassW(&wc));
    window = CreateWindowW(wc.lpszClassName, L"Hidden modal lifecycle", WS_POPUP, 0, 0, 320, 180, NULL, NULL,
                           wc.hInstance, NULL);
    assert(window && !IsWindowVisible(window) && !*ini);
    displayPeriod = 1000. / 165;
    assert(!flowRecords);
    assert(nativeModalMessage(WM_NCLBUTTONDOWN, HTCAPTION));
    assert(nativeModalMessage(WM_NCLBUTTONDOWN, HTSYSMENU));
    assert(nativeModalMessage(WM_NCLBUTTONDOWN, HTBOTTOMRIGHT));
    assert(nativeModalMessage(WM_NCLBUTTONDOWN, HTCLOSE));
    assert(nativeModalMessage(WM_NCRBUTTONUP, HTCAPTION));
    assert(nativeModalMessage(WM_SYSKEYDOWN, VK_SPACE));
    assert(nativeModalMessage(WM_SYSCOMMAND, SC_KEYMENU | 1));
    assert(nativeModalMessage(WM_SYSCOMMAND, SC_MOUSEMENU));
    assert(nativeModalMessage(WM_SYSCOMMAND, SC_MOVE));
    assert(!nativeModalMessage(WM_PAINT, 0) && !nativeModalMessage(WM_CLOSE, 0));
    assert(modalDefaultProc(window, WM_NULL, 0, 0) == DefWindowProcW(window, WM_NULL, 0, 0));
    assert(!modalDepth && !modalThread);
    beginModalUpdates();
    assert(modalDepth == 1 && modalThread && modalFallback);
    HANDLE worker = modalThread;
    unsigned generation = modalGeneration;
    // A boundary guard is active before the nested native notification.
    proc(window, WM_ENTERSIZEMOVE, 0, 0);
    assert(modalDepth == 2 && worker == modalThread);
    proc(window, WM_ENTERMENULOOP, 0, 0);
    assert(modalDepth == 3 && worker == modalThread);
    MSG m;
    assert(waitPulse(&m) && m.wParam == generation && modalPending);
    Sleep(50);
    MSG other;
    assert(!PeekMessageW(&other, window, MODAL_PULSE, MODAL_PULSE, PM_REMOVE));
    DispatchMessageW(&m);
    assert(waitPulse(&m));
    // A native dispatch can consume the posted pulse during a watchdog render.
    // Simulate this re-entry without a real menu, mouse, or visible window.
    modalFrame = 1;
    DispatchMessageW(&m);
    if (!waitPulse(&m)) {
        fprintf(stderr, "FAIL reentrant pulse left the producer blocked (pending=%ld)\n", modalPending);
        modalFrame = 0;
        stopModalUpdates();
        DestroyWindow(window);
        return 11;
    }
    modalFrame = 0;
    modalLastPulse = GetTickCount64() - 100;
    dispatchModalPulse(0, 1);
    assert(GetTickCount64() - modalLastPulse < 35 && modalPending);
    proc(window, WM_EXITMENULOOP, 0, 0);
    assert(modalDepth == 2 && worker == modalThread);
    proc(window, WM_EXITSIZEMOVE, 0, 0);
    assert(modalDepth == 1 && worker == modalThread);
    endModalUpdates();
    assert(!modalDepth && !modalThread && !modalTimer && !modalStop && !modalPending && modalRefresh);
    // An obsolete message can never clear a new generation's pending pulse.
    beginModalUpdates();
    assert(modalGeneration != generation && waitPulse(&m) && modalPending);
    modalFrame = 1;
    dispatchModalPulse(generation, 0);
    assert(modalPending);
    Sleep(20);
    assert(!PeekMessageW(&other, window, MODAL_PULSE, MODAL_PULSE, PM_REMOVE));
    modalFrame = 0;
    DispatchMessageW(&m);
    endModalUpdates();
    while (PeekMessageW(&m, window, MODAL_PULSE, MODAL_PULSE, PM_REMOVE)) {}
    Sleep(35);
    assert(!PeekMessageW(&m, window, MODAL_PULSE, MODAL_PULSE, PM_REMOVE));
    for (int i = 0; i < 80; i++) assert(PostMessageW(window, TEST_EVENT, 0, 0));
    pumpInput();
    assert(hits > 0 && hits <= 32);
    for (int i = 0; i < 10 && hits < 80; i++) pumpInput();
    assert(hits == 80);
    printf("PASS shared native boundary; nested scope; coalescing; reentry recovery; stale reentry; no idle pulse; bounded queue\n");
    if (argc == 2) {
        assert(SetEnvironmentVariableA("COMPACT_FLOW_TRACE", argv[1]));
        flowOpen();
        assert(flowRecords && flowFile);
        for (int i = 0; i < FLOW_LIMIT + 3; i++) flowEvent("test", i, 0, 0, 0);
        flowClose();
        assert(!flowRecords && !flowFile);
        flowOpen(); // CREATE_NEW must never clobber existing output.
        assert(!flowRecords && !flowFile);
        FILE *f = fopen(argv[1], "r");
        assert(f);
        char line[256];
        assert(fgets(line, sizeof line, f) && strstr(line, "overwritten,3"));
        assert(fgets(line, sizeof line, f) && strstr(line, "qpc,kind"));
        assert(fgets(line, sizeof line, f) && strstr(line, ",test,0,0,3,"));
        unsigned count = 1;
        while (fgets(line, sizeof line, f)) count++;
        fclose(f);
        assert(count == FLOW_LIMIT);
        printf("PASS opt-in bounded chronological trace; safe create-only output\n");
    }
    assert(!capture && !list && !client && !IsWindowVisible(window));
    DestroyWindow(window);
    return 0;
}
