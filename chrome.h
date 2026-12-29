// UI is rasterized separately from the meter surface. Oversample the controls
// and average a 2 x 2 pixel square to soften curves at fractional display scales.
typedef struct {
    HDC memory, previous;
    HBITMAP bitmap;
    uint32_t *pixels;
    int width, height;
} UiLayer;
static UiLayer panelLayer, barLayer, cornerLayer;
static void releaseLayer(UiLayer *layer) {
    if (layer->memory)
        DeleteDC(layer->memory);
    if (layer->bitmap)
        DeleteObject(layer->bitmap);
    *layer = (UiLayer){0};
}
static int beginLayer(UiLayer *layer, HDC parent, int w, int h) {
    if (w <= 0 || h <= 0)
        return 0;
    if (layer->width != w || layer->height != h) {
        releaseLayer(layer);
        BITMAPINFO info = {0};
        info.bmiHeader = (BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER), 2 * w, -2 * h, 1, 32, BI_RGB};
        layer->bitmap = CreateDIBSection(parent, &info, DIB_RGB_COLORS, (void **)&layer->pixels, NULL, 0);
        layer->memory = CreateCompatibleDC(parent);
        if (!layer->bitmap || !layer->memory) {
            releaseLayer(layer);
            return 0;
        }
        SelectObject(layer->memory, layer->bitmap);
        SetBkMode(layer->memory, TRANSPARENT);
        layer->width = w;
        layer->height = h;
    }
    layer->previous = dc;
    dc = layer->memory;
    return 1;
}
static void endLayer(UiLayer *layer, HDC dest, int x, int y) {
    int w = layer->width, h = layer->height;
    GdiFlush();
    for (int j = 0; j < h; j++) {
        uint32_t *src = layer->pixels + j * 4 * w, *out = layer->pixels + j * w;
        for (int i = 0; i < w; i++, src += 2) {
            uint32_t a = src[0], b = src[1], c = src[2 * w], d = src[2 * w + 1];
            uint32_t rb = 0xff00ff, g = 0xff00;
            out[i] = ((((a & rb) + (b & rb) + (c & rb) + (d & rb) + 0x20002) >> 2) & rb) |
                     ((((a & g) + (b & g) + (c & g) + (d & g) + 0x200) >> 2) & g);
        }
    }
    BITMAPINFO info = {0};
    info.bmiHeader = (BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    SetDIBitsToDevice(dest, x, y, w, h, 0, 0, 0, h, layer->pixels, &info, DIB_RGB_COLORS);
    SelectObject(dc, GetStockObject(SYSTEM_FONT));
    dc = layer->previous;
}
// Center visible ink. Font line boxes include space above capitals and below
// digits that makes fixed offsets look uneven across fonts and DPI settings.
static void inkText(int anchor, int cy, HFONT font, COLORREF col, const WCHAR *s, int count, int align) {
    if (count <= 0)
        return;
    SelectObject(dc, font);
    SetTextColor(dc, col);
    MAT2 matrix = {0};
    matrix.eM11.value = matrix.eM22.value = 1;
    int top = 0, bottom = 0, advance = 0, left = INT_MAX, right = 0;
    for (int i = 0; i < count; i++) {
        GLYPHMETRICS gm;
        if (GetGlyphOutlineW(dc, s[i], GGO_METRICS, &gm, 0, NULL, &matrix) == GDI_ERROR) {
            left = INT_MAX;
            break;
        }
        if (gm.gmBlackBoxX && gm.gmBlackBoxY) {
            int a = advance + gm.gmptGlyphOrigin.x;
            left = min(left, a);
            right = max(right, a + (int)gm.gmBlackBoxX);
            top = max(top, gm.gmptGlyphOrigin.y);
            bottom = min(bottom, gm.gmptGlyphOrigin.y - (int)gm.gmBlackBoxY);
        }
        advance += gm.gmCellIncX;
    }
    if (left == INT_MAX) {
        TEXTMETRICW tm;
        GetTextMetricsW(dc, &tm);
        SetTextAlign(dc, align | TA_TOP);
        TextOutW(dc, anchor, cy - tm.tmHeight / 2, s, count);
        return;
    }
    int x = anchor - (align == TA_CENTER ? (left + right) / 2 : align == TA_RIGHT ? right : left);
    SetTextAlign(dc, TA_LEFT | TA_BASELINE);
    TextOutW(dc, x, cy + (top + bottom + 1) / 2, s, count);
}
static void centeredText(int x, int cy, HFONT f, COLORREF col, const char *s, int align) {
    WCHAR wide[160];
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, wide, 160);
    inkText(x, cy, f, col, wide, n - 1, align);
}
static void glass(int x, int y, int w, int h, COLORREF face, int light) {
    // Faint top highlight and a narrow rim. Small swatches retain their exact colors.
    COLORREF rim = light ? RGB(208, 215, 228) : RGB(65, 68, 83);
    pill(x, y, w, h, rim);
    pill(x + 2, y + 2, w - 4, h - 4, face);
    int span = w - h;
    if (span > 0)
        box(x + h / 2, y + 2, span, 1, light ? RGB(255, 255, 255) : RGB(84, 88, 100));
}

static COLORREF uiTint(COLORREF a, COLORREF b, double t) {
    return RGB(round(GetRValue(a) * (1 - t) + GetRValue(b) * t),
               round(GetGValue(a) * (1 - t) + GetGValue(b) * t),
               round(GetBValue(a) * (1 - t) + GetBValue(b) * t));
}
static void chevron(int x, int y, int dx, int dy, int weight, COLORREF col) {
    POINT v[] = {
        {x - dx / 2 - dy, y - dy / 2 + dx}, {x + dx / 2, y + dy / 2}, {x - dx / 2 + dy, y - dy / 2 - dx}};
    stroke(v, 3, col, weight);
}
