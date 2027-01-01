#pragma once
// Top-down XRGB8888 surface supplied by the host. All coordinates use pixels.
// Text is deferred until the host has finished painting the graph.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct {
    int x, y;
} Vertex;
typedef struct {
    int x, y, align, small;
    uint32_t color;
    char text[80];
} Caption;
typedef struct {
    uint32_t *data;
    int stride, left, top, right, bottom;
    int captions;
    Caption labels[48];
} Plot;
static Plot plot;
enum { START_TEXT, CENTER_TEXT, END_TEXT };
static void caption(int x, int y, int small, uint32_t c, const char *s, int align) {
    if (plot.captions >= 48) return;
    Caption *a = &plot.labels[plot.captions++];
    *a = (Caption){x, y, align, small, c, {0}};
    snprintf(a->text, sizeof a->text, "%s", s);
}
static uint32_t rgb8(unsigned r, unsigned g, unsigned b) { return r | (g << 8) | (b << 16); }
static uint32_t pixelValue(uint32_t c) { return ((c & 255) << 16) | (c & 0xff00) | ((c >> 16) & 255); }
#ifdef COMPACT_NATIVE_BACKGROUND
static int plotColorKey;
static inline int transparentPlotPixel(uint32_t c){return plotColorKey&&(c&0xffffff)==0x010203;}
static inline uint32_t solidPlotPixel(uint32_t c){return transparentPlotPixel(c)?0x010204:c;}
#else
static inline int transparentPlotPixel(uint32_t c){return c==0x010203;}
static inline uint32_t solidPlotPixel(uint32_t c){return c;}
#endif
static void plotBox(int x, int y, int w, int h, uint32_t c) {
    int x1 = min(x + w, plot.right), y1 = min(y + h, plot.bottom);
    x = max(x, plot.left);
    y = max(y, plot.top);
    if (x >= x1 || y >= y1) return;
    uint32_t pixel = solidPlotPixel(pixelValue(c));
    for (; y < y1; y++) {
        uint32_t *row = plot.data + (size_t)y * plot.stride;
        for (int i = x; i < x1; i++)
            row[i] = pixel;
    }
}
static uint32_t tint(uint32_t c, unsigned strength) {
    return (((c & 0xff00ff) * strength >> 8) & 0xff00ff) | (((c & 0xff00) * strength >> 8) & 0xff00);
}
static void plotColumn(int x, int y, int width, int height, uint32_t color) {
    if (height < 1 || width < 1) return;
    uint32_t p = pixelValue(color);
    int end = min(plot.bottom, y + height), right = min(plot.right, x + width);
    x = max(x, plot.left);
    if (x >= right) return;
    int step = (102 << 12) / height;
    for (int j = max(y, plot.top); j < end; j++) {
        uint32_t c = solidPlotPixel(tint(p, 256 - (((j - y) * step) >> 12)));
        uint32_t *row = plot.data + (size_t)j * plot.stride;
        for (int k = x; k < right; k++)
            row[k] = c;
    }
}
static inline void plotSoft(int x, int y, uint32_t p, int opacity) {
    if (x < plot.left || x >= plot.right || y < plot.top || y >= plot.bottom || opacity <= 0) return;
    uint32_t *out = plot.data + (size_t)y * plot.stride + x;
    // Avoid a dark fringe over a color-keyed wallpaper.
    if (transparentPlotPixel(*out)) {
        if (opacity > 90) *out = solidPlotPixel(p);
        return;
    }
    *out = solidPlotPixel(tint(*out, 256 - opacity) + tint(p, opacity));
}
static void plotStroke(const Vertex *points, int count, uint32_t color, int thickness) {
    uint32_t p = pixelValue(color);
    for (int i = 1; i < count; i++) {
        int x = points[i - 1].x, y = points[i - 1].y, b = points[i].x, d = points[i].y;
        if (thickness == 1 && x != b && y != d) {
            int steep = abs(d - y) > abs(b - x);
            int major = steep ? y : x, minor = steep ? x : y;
            int distance = (steep ? d : b) - major;
            int countPixels = abs(distance), step = distance < 0 ? -1 : 1;
            int rise = (((steep ? b : d) - minor) * 256) / countPixels;
            for (int j = 0; j < countPixels; j++) {
                int u = major + j * step, sub = minor * 256 + j * rise;
                int v = sub / 256, f = sub - v * 256;
                if (f < 0) {
                    v--;
                    f += 256;
                }
                plotSoft(steep ? v : u, steep ? u : v, p, 256 - f);
                plotSoft(steep ? v + 1 : u, steep ? u : v + 1, p, f);
            }
            continue;
        }
        int dx = abs(b - x), dy = -abs(d - y), sx = x < b ? 1 : -1, sy = y < d ? 1 : -1, error = dx + dy;
        for (;;) {
            if (thickness > 1)
                plotBox(x, y, thickness, thickness, color);
            else if (x >= plot.left && x < plot.right && y >= plot.top && y < plot.bottom)
                plot.data[(size_t)y * plot.stride + x] = solidPlotPixel(p);
            if (x == b && y == d) break;
            int e = error * 2;
            if (e >= dy) {
                error += dy;
                x += sx;
            }
            if (e <= dx) {
                error += dx;
                y += sy;
            }
        }
    }
}
