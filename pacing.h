// Follow the monitor containing the window. Do not request system-wide timer changes.
static HANDLE frameTimer;
static LARGE_INTEGER frequency, started;
static double displayPeriod;
static double clockMs(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return 1000. * t.QuadPart / frequency.QuadPart;
}
static void pace(void) {
    static double deadline, nextCheck;
    double now = clockMs();
    if (now >= nextCheck) {
        MONITORINFOEXW mi = {0};
        mi.cbSize = sizeof mi;
        DEVMODEW dm = {0};
        dm.dmSize = sizeof dm;
        if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), (MONITORINFO *)&mi) &&
            EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1)
            displayPeriod = 1000. / dm.dmDisplayFrequency;
        else
            displayPeriod = 1000. / 120;
        nextCheck = now + 1000;
    }
    double begin = 1000. * started.QuadPart / frequency.QuadPart;
    if (deadline < begin - displayPeriod || deadline > begin + displayPeriod) deadline = begin;
    deadline += displayPeriod;
    double left = deadline - now;
    if (left < 0.001) return;
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(left * 10000);
    if (frameTimer && SetWaitableTimer(frameTimer, &due, 0, NULL, NULL, FALSE))
        WaitForSingleObject(frameTimer, 100);
    else
        Sleep((DWORD)ceil(left));
}
