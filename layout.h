// A single geometry pass drives drawing, cursor feedback and drag targets.
typedef struct {
    int *position, axis, size, lower, upper;
    RECT strip;
} Divider;
static RECT panes[MAX_PANES];
static Divider dividers[MAX_PANES - 1];
static int dividerCount, dragSplit = -1, dragSource = -1, dragTarget = -1;
static int boundary(int *position, int axis, int size, int index, int count, int low, int start, int end) {
    int gap = min(px(axis ? 36 : 40), size / (count + 1));
    int high = size - (count - index) * gap;
    int value = *position ? MulDiv(*position, size, 1000) : size * index / count;
    int at = max(low + gap, min(high, value));
    // Short rows need a body as well as a divider. Keep the usual forgiving
    // target where there is space, but do not consume the entire small cell.
    int hit = max(1, min(px(5), gap / 3));
    dividers[dividerCount++] = (Divider){
        position, axis,
        size,     low + gap,
        high,     axis ? (RECT){start, at - hit, end, at + hit} : (RECT){at - hit, start, at + hit, end}};
    return at;
}
static int *linearSplit(int vertical, int i) {
    if (i < 5) return (vertical ? layout.vertical : layout.horizontal) + i;
    return (vertical ? work.vertical : work.horizontal) + i - 5;
}
static void arrange(int w, int h) {
    dividerCount = 0;
    int across = layout.shape == ACROSS, down = layout.shape == DOWN;
    int count = meterCount;
    // Keep the compact trailing pair on existing layouts. It participates
    // in hit testing and ordering just like each of the other panes.
    if (count > 1 && meterList[count - 1] == LEVELS && !down) {
        int gap = min(px(38), w / (count + 1));
        int edge = work.rail ? MulDiv(work.rail, w, 1000) : w - px(46);
        int low = (count - 1) * gap;
        edge = max(low, min(w - gap, edge));
        int hit = max(1, min(px(5), gap / 3));
        dividers[dividerCount++] = (Divider){&work.rail, 0, w, low, w - gap, {edge - hit, 0, edge + hit, h}};
        panes[--count] = (RECT){edge, 0, w, h};
        w = edge;
    }
    int rows = across ? 1 : down ? count : (count + 1) / 2;
    int i = 0, y = 0;
    for (int row = 0; row < rows; row++) {
        int cols = across ? count : down ? 1 : min(2, count - i);
        int *split = down ? linearSplit(1, row) : row < 2 ? layout.rows + row : &work.row;
        int bottom = row == rows - 1 ? h : boundary(split, 1, h, row + 1, rows, y, 0, w);
        int x = 0;
        for (int col = 0; col < cols; col++) {
            int right = w;
            if (col < cols - 1) {
                int *p = across ? linearSplit(0, col) : row < 3 ? layout.columns + row : &work.column;
                right = boundary(p, 0, w, col + 1, cols, x, y, bottom);
            }
            panes[i++] = (RECT){x, y, right, bottom};
            x = right;
        }
        y = bottom;
    }
}
// In a row, take the stereo pair's width along when it changes places.
// A trailing strip uses a separate fraction so old divider records still fit.
static void swapPanes(int a, int b) {
    int tmp = meterList[a];
    meterList[a] = meterList[b];
    meterList[b] = tmp;
    if (layout.shape == ACROSS && (tmp == LEVELS || meterList[a] == LEVELS)) {
        int widths[MAX_PANES], total = 0;
        for (int i = 0; i < meterCount; i++) {
            RECT cell = panes[i == a ? b : i == b ? a : i];
            widths[i] = cell.right - cell.left;
            total += widths[i];
        }
        int count = meterCount;
        if (meterList[count - 1] == LEVELS) {
            int edge = total - widths[--count];
            work.rail = MulDiv(edge, 1000, total);
            total = edge;
        }
        int x = 0;
        for (int i = 0; i < count - 1; i++) {
            x += widths[i];
            *linearSplit(0, i) = MulDiv(x, 1000, total);
        }
    }
    commitOrder();
}
static int paneAt(POINT p) {
    for (int i = 0; i < meterCount; i++)
        if (PtInRect(&panes[i], p)) return i;
    return -1;
}
static int compactCaptionLane(RECT *lane) {
    // A stack of tiny panes cannot share a tall full-width caption with
    // all of its controls and dividers. Use part of the existing clear gap
    // between the two toolbar groups. Each other x position remains a body
    // or divider target, even where this lane spans the first two panes.
    if (locked || layout.shape != DOWN || meterCount < 6 || panes[0].bottom >= px(24)) return 0;
    int w = panes[0].right;
    int left = px(w < px(320) ? 157 : 217), right = w - px(93);
    int gap = right - left;
    if (gap < px(12)) return 0;
    int width = min(px(40), max(px(8), gap / 3));
    if (w < px(320)) left = right - width;
    *lane = (RECT){left, px(5), left + width, px(5) + px(12)};
    return 1;
}
static int dividerAt(POINT p) {
    RECT lane;
    if (compactCaptionLane(&lane) && PtInRect(&lane, p)) return -1;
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
    for (int i = dragSplit + 1; d.position != &work.rail && i < dividerCount; i++) {
        Divider other = dividers[i];
        if (d.axis == other.axis && (d.axis || d.strip.top == other.strip.top)) {
            int count = d.axis ? (layout.shape == DOWN ? meterCount : (meterCount + 1) / 2) : meterCount;
            d.upper = MulDiv(*other.position, d.size, 1000) - min(px(d.axis ? 36 : 40), d.size / (count + 1));
            break;
        }
    }
    *d.position = MulDiv(max(d.lower, min(d.upper, v)), 1000, d.size);
    changed();
}
static void fitMonitor(void) {
    if (locked) return;
    if (IsZoomed(window)) ShowWindow(window, SW_RESTORE);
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
