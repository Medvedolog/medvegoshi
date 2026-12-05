/* C rasterizer for packed Noto Sans Bold spans; no MicroPython dependency.
 * Color layout: framebuf's RGB565 halfwords are byte-swapped for ILI9341
 * wire order, so the two backing bytes are the canonical big-endian RGB565.
 */
#include "rgb565_font.h"

#define FONT_MAX_GLYPHS 32
#define FONT_MAX_DIM 1024
#define FONT_PAD 3

/* Python's //4 rounds toward negative infinity, unlike C integer division. */
static int floor_quarter(int v)
{
    return v >= 0 ? v / 4 : -((3 - v) / 4);
}

static uint16_t blend565(uint16_t fg, uint16_t bg, unsigned alpha)
{
    unsigned inv = 3u - alpha;
    unsigned r = (((fg >> 11) * alpha + (bg >> 11) * inv + 1u) / 3u);
    unsigned g = ((((fg >> 5) & 63u) * alpha +
                   ((bg >> 5) & 63u) * inv + 1u) / 3u);
    unsigned b = (((fg & 31u) * alpha + (bg & 31u) * inv + 1u) / 3u);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static size_t read_offset(const uint8_t *offsets, size_t index)
{
    size_t off = index * 2u;
    return (size_t)offsets[off] | ((size_t)offsets[off + 1] << 8);
}

bool medve_font_draw(uint8_t *dst, size_t dst_bytes, int width, int height,
                     const uint8_t *glyphs, size_t glyph_count,
                     int x, int y, uint16_t wire_color, bool compact,
                     const uint8_t *advances, size_t advance_count,
                     const uint8_t *offsets, size_t offsets_bytes,
                     const uint8_t *spans, size_t spans_bytes)
{
    if (!dst || !glyphs || !advances || !offsets || !spans ||
        width <= 0 || height <= 0 ||
        width > FONT_MAX_DIM || height > FONT_MAX_DIM ||
        x < -4096 || x > 4096 || y < -4096 || y > 4096 ||
        dst_bytes != (size_t)width * (size_t)height * 2u ||
        advance_count == 0 || advance_count > 255 ||
        offsets_bytes != (advance_count + 1u) * 2u ||
        spans_bytes > 65535 ||
        (spans_bytes & 1u) != 0 ||
        glyph_count > FONT_MAX_GLYPHS) {
        return false;
    }

    /* Validate the whole font input before modifying a framebuffer byte. */
    for (size_t n = 0; n < glyph_count; ++n) {
        uint8_t glyph = glyphs[n];
        if ((size_t)glyph >= advance_count) {
            return false;
        }
        size_t start = read_offset(offsets, glyph);
        size_t end = read_offset(offsets, (size_t)glyph + 1u);
        if (start > end || end > spans_bytes ||
            (start & 1u) != 0 || (end & 1u) != 0) {
            return false;
        }
    }

    uint16_t fg = (uint16_t)((wire_color << 8) | (wire_color >> 8));
    int xq = compact ? 0 : x * 4;
    for (size_t n = 0; n < glyph_count; ++n) {
        uint8_t glyph = glyphs[n];
        size_t at = read_offset(offsets, glyph);
        size_t end = read_offset(offsets, (size_t)glyph + 1u);
        int origin = floor_quarter(xq + 2) - FONT_PAD;
        while (at < end) {
            uint8_t hi = spans[at];
            uint8_t lo = spans[at + 1u];
            int pos = ((hi & 1) << 4) | (lo >> 4);
            unsigned alpha = (hi >> 1) & 3u;
            int length = (lo & 15) + 1;
            int row = y + ((hi >> 3) * (compact ? 3 : 4)) / 4;
            int left, right;
            if (compact) {
                int px0 = origin + pos;
                left = x + floor_quarter(px0 * 3 + 2);
                right = x + floor_quarter((px0 + length) * 3 + 2);
                if (right <= left) {
                    right = left + 1;
                }
            } else {
                left = origin + pos;
                right = left + length;
            }
            if (row >= 0 && row < height && alpha != 0u &&
                right > 0 && left < width) {
                if (left < 0) left = 0;
                if (right > width) right = width;
                size_t p = ((size_t)row * (size_t)width + (size_t)left) * 2u;
                for (int col = left; col < right; ++col, p += 2u) {
                    uint16_t out = fg;
                    if (alpha != 3u) {
                        uint16_t bg = (uint16_t)(((uint16_t)dst[p] << 8) |
                                                 dst[p + 1u]);
                        out = blend565(fg, bg, alpha);
                    }
                    dst[p] = (uint8_t)(out >> 8);
                    dst[p + 1u] = (uint8_t)out;
                }
            }
            at += 2u;
        }
        xq += advances[glyph];
    }
    return true;
}
