/* Shared RGB565 game scenery. Ported from desenho.py::FASES/ceu/chao.
 * No RTC, Wi-Fi, Python or LVGL dependencies; phase is manual until a
 * trusted clock/weather source is integrated.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    MEDVE_SCENE_NIGHT_LATE = 0, MEDVE_SCENE_DAWN, MEDVE_SCENE_DAY,
    MEDVE_SCENE_SUNSET, MEDVE_SCENE_TWILIGHT, MEDVE_SCENE_NIGHT,
    MEDVE_SCENE_PHASE_COUNT
} medve_scene_phase_t;

medve_scene_phase_t medve_scene_current(void);
void medve_scene_set(medve_scene_phase_t phase);
void medve_scene_next(int direction);
const char *medve_scene_name(medve_scene_phase_t phase);

/* Draw the 240x240 visible game landscape compressed to a caller buffer.
 * Returns false without touching dst on invalid pointers/dimensions. */
bool medve_scene_render(uint16_t *dst, int width, int height,
                        medve_scene_phase_t phase, uint32_t t_ms);

/* The original animal renderers clear to 0 before painting. Zero pixels
 * are transparent and are replaced by the background. Nonzero artwork
 * is preserved, including the original palette and eye outlines. */
bool medve_scene_compose(uint16_t *animal, const uint16_t *background,
                         int width, int height);

/* Same color palette, with parallax trees and an unbroken grass trail. */
bool medve_scene_explore(uint16_t *dst,int width,int height,
                          medve_scene_phase_t phase,uint32_t t_ms,uint32_t offset);
