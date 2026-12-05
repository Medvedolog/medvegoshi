/* Native RGB565 Noto spans for the ES3C28P game renderer.
 * API is dependency-free for host differential tests.
 * Glyph raster data remains in ports/v1_menu_font.py (SIL OFL 1.1).
 */
#ifndef MEDVE_RGB565_FONT_H
#define MEDVE_RGB565_FONT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool medve_font_draw(uint8_t *dst, size_t dst_bytes, int width, int height,
                     const uint8_t *glyphs, size_t glyph_count,
                     int x, int y, uint16_t wire_color, bool compact,
                     const uint8_t *advances, size_t advance_count,
                     const uint8_t *offsets, size_t offsets_bytes,
                     const uint8_t *spans, size_t spans_bytes);

#endif
