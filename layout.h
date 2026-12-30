// A single geometry pass drives drawing, cursor feedback and drag targets.
typedef struct {
    int *position, axis, size, lower, upper;
    RECT strip;
} Divider;
static RECT panes[MAX_PANES];
static Divider dividers[MAX_PANES - 1];
static int dividerCount, dragSplit = -1, dragSource = -1, dragTarget = -1;
static int boundary(int *position, int axis, int size, int index, int count, int low, int start, int end) {
    int gap = min(px(axis ? 65 : 100), size / (count + 1));
    int high = size - (count - index) * gap;
    int value = *position ? MulDiv(*position, size, 1000) : size * index / count;
    int at = max(low + gap, min(high, value));
    int hit = max(3, px(5));
    dividers[dividerCount++] = (Divider){
        position, axis,
        size,     low + gap,
        high,     axis ? (RECT){start, at - hit, end, at + hit} : (RECT){at - hit, start, at + hit, end}};
    return at;
}
static void arrange(int w, int h) {
    dividerCount = 0;
    int across = layout.shape == ACROSS, down = layout.shape == DOWN;
    int rows = across ? 1 : down ? meterCount : (meterCount + 1) / 2;
    int i = 0, y = 0;
    for (int row = 0; row < rows; row++) {
        int cols = across ? meterCount : down ? 1 : min(2, meterCount - i);
        int bottom = row == rows - 1 ? h
                                     : boundary(down ? layout.vertical + row : layout.rows + row, 1, h,
                                                row + 1, rows, y, 0, w);
        int x = 0;
        for (int col = 0; col < cols; col++) {
            int right = col == cols - 1 ? w
                                        : boundary(across ? layout.horizontal + col : layout.columns + row, 0,
                                                   w, col + 1, cols, x, y, bottom);
            panes[i++] = (RECT){x, y, right, bottom};
            x = right;
        }
        y = bottom;
    }
}
static int paneAt(POINT p) {
    for (int i = 0; i < meterCount; i++)
        if (PtInRect(&panes[i], p)) return i;
    return -1;
}
static int dividerAt(POINT p) {
    for (int i = 0; i < dividerCount; i++)
        if (PtInRect(&dividers[i].strip, p)) return i;
    return -1;
}
static void moveDivider(POINT p) {
    if (dragSplit < 0 || dragSplit >= dividerCount) return;
    Divider d = dividers[dragSplit];
    int v = d.axis ? p.y : p.x;
    // Anchor the untouched neighbors even if they still use equal spacing.
    for (int i = 0; i < dividerCount; i++) {
        Divider a = dividers[i];
        if (!*a.position)
            *a.position =
                MulDiv(a.axis ? a.strip.top + a.strip.bottom : a.strip.left + a.strip.right, 500, a.size);
    }
    for (int i = dragSplit + 1; i < dividerCount; i++) {
        Divider other = dividers[i];
        if (d.axis == other.axis && (d.axis || d.strip.top == other.strip.top)) {
            int count = d.axis ? (layout.shape == DOWN ? meterCount : (meterCount + 1) / 2) : meterCount;
            d.upper =
                MulDiv(*other.position, d.size, 1000) - min(px(d.axis ? 65 : 100), d.size / (count + 1));
            break;
        }
    }
    *d.position = MulDiv(max(d.lower, min(d.upper, v)), 1000, d.size);
    changed();
}
static void fitMonitor(void) {
    if (locked) return;
    releaseDock();
    MONITORINFO mi = {sizeof mi};
    RECT r;
    GetWindowRect(window, &r);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi)) return;
    RECT a = mi.rcWork;
    int h = min(a.bottom - a.top, r.bottom - r.top);
    SetWindowPos(window, NULL, a.left, max(a.top, min(r.top, a.bottom - h)), a.right - a.left, h,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}
