/* Compact RGB565 software painter for generated Ryska procedural art.
 * All shape coordinates/colors originate from zoo/animals/ryska/face.py.
 * Canvas sizes and clipping are explicit; no heap or platform dependency.
 */
#include "ryska_art.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint8_t kind, flags, count, unused;
    int16_t x, y, a, b;
    uint16_t color, first;
} medve_ryska_draw_command_t;

typedef struct {
    uint16_t first, count;
} medve_ryska_frame_info_t;

#include "ryska_frames.inc"

enum { MAX_POLYGON_POINTS = 32 };
static const float scale = 1.12f;

typedef struct { uint16_t *buf; int w, h; } paint_t;

static int center_x(const paint_t *p, int16_t q4)
{
    return (int)lroundf((float)p->w * 0.5f + ((float)q4 / 4.0f) * scale);
}
static int center_y(const paint_t *p, int16_t q4)
{
    return (int)lroundf((float)p->h - 14.0f + ((float)q4 / 4.0f) * scale);
}
static int length_px(int16_t q4)
{
    return (int)lroundf((float)q4 * scale / 4.0f);
}
static void dot(const paint_t *p, int x, int y, uint16_t color)
{
    if (x >= 0 && y >= 0 && x < p->w && y < p->h)
        p->buf[(size_t)y * (size_t)p->w + (size_t)x] = color;
}
static void ellipse(const paint_t *p, int x, int y, int rx, int ry,
                    uint16_t color)
{
    if (rx < 1) rx = 1;
    if (ry < 1) ry = 1;
    int x0 = x - rx, x1 = x + rx, y0 = y - ry, y1 = y + ry;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= p->w) x1 = p->w - 1;
    if (y1 >= p->h) y1 = p->h - 1;
    for (int yy = y0; yy <= y1; ++yy) {
        float dy = (float)(yy - y) / (float)ry;
        for (int xx = x0; xx <= x1; ++xx) {
            float dx = (float)(xx - x) / (float)rx;
            if (dx * dx + dy * dy <= 1.0f) dot(p, xx, yy, color);
        }
    }
}
static void rectangle(const paint_t *p, int x0, int y0,
                      int width, int height, uint16_t color)
{
    int x1 = x0 + width;
    int y1 = y0 + height;
    if (x0 > x1) { int tmp = x0; x0 = x1; x1 = tmp; }
    if (y0 > y1) { int tmp = y0; y0 = y1; y1 = tmp; }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= p->w) x1 = p->w - 1;
    if (y1 >= p->h) y1 = p->h - 1;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) dot(p, x, y, color);
}
static void polygon(const paint_t *p, const medve_ryska_draw_command_t *c)
{
    if (c->count < 3 || c->count > MAX_POLYGON_POINTS) return;
    int xs[MAX_POLYGON_POINTS], ys[MAX_POLYGON_POINTS];
    int min_y = p->h, max_y = -1;
    for (unsigned i = 0; i < c->count; ++i) {
        size_t pos = ((size_t)c->first + i) * 2;
        xs[i] = center_x(p, (int16_t)(c->x + ryska_vertices[pos]));
        ys[i] = center_y(p, (int16_t)(c->y + ryska_vertices[pos + 1]));
        if (ys[i] < min_y) min_y = ys[i];
        if (ys[i] > max_y) max_y = ys[i];
    }
    if (min_y < 0) min_y = 0;
    if (max_y >= p->h) max_y = p->h - 1;
    for (int y = min_y; y <= max_y; ++y) {
        int crossings[MAX_POLYGON_POINTS], count = 0;
        for (unsigned i = 0; i < c->count; ++i) {
            unsigned next = (i + 1) % c->count;
            int y0 = ys[i], y1 = ys[next];
            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y)) {
                int x = xs[i] + (int)((long)(y - y0) *
                            (xs[next] - xs[i]) / (y1 - y0));
                crossings[count++] = x;
            }
        }
        for (int i = 1; i < count; ++i) {
            int value = crossings[i], j = i;
            while (j && crossings[j - 1] > value) {
                crossings[j] = crossings[j - 1]; --j;
            }
            crossings[j] = value;
        }
        for (int i = 0; i + 1 < count; i += 2)
            rectangle(p, crossings[i], y, crossings[i + 1] - crossings[i],
                      0, c->color);
    }
}
static void arc(const paint_t *p, int x, int y, int rx, int ry,
                int direction, int width, uint16_t color)
{
    if (rx < 1) rx = 1;
    if (ry < 1) ry = 1;
    if (width < 1) width = 1;
    /* The original procedural renderer uses one of two semicircles.
       Approximate its antialias-free stroke with overlapping pixel dots. */
    for (int i = 0; i <= 42; ++i) {
        float a = (float)i * 3.14159265f / 42.0f;
        int xx = x + (int)lroundf(cosf(a) * rx);
        int yy = y + (int)lroundf(sinf(a) * ry) *
                      (direction == 1 ? -1 : 1);
        for (int sy = -width / 2; sy <= width / 2; ++sy)
            for (int sx = -width / 2; sx <= width / 2; ++sx)
                dot(p, xx + sx, yy + sy, color);
    }
}

bool medve_ryska_render(uint16_t *pixels, int width, int height,
                        medve_ryska_frame_t frame)
{
    if (!pixels || width < 40 || width > 320 || height < 40 ||
        height > 320 || (int)frame < 0 || (int)frame >= MEDVE_RYSKA_FRAME_COUNT)
        return false;
    paint_t p = {pixels, width, height};
    memset(pixels, 0, (size_t)width * (size_t)height * sizeof(*pixels));
    const medve_ryska_frame_info_t info = ryska_frame_index[frame];
    for (unsigned i = 0; i < info.count; ++i) {
        const medve_ryska_draw_command_t *c = &ryska_draws[info.first + i];
        int x = center_x(&p, c->x), y = center_y(&p, c->y);
        int a = length_px(c->a), b = length_px(c->b);
        switch (c->kind) {
        case 1: ellipse(&p, x, y, a, b, c->color); break;
        case 2: rectangle(&p, x, y, a, b, c->color); break;
        case 3: polygon(&p, c); break;
        case 4: arc(&p, x, y, a, b, c->flags,
                    length_px((int16_t)c->first), c->color); break;
        default: return false;
        }
    }
    return true;
}
