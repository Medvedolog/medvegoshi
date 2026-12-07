/* Native interactive Ryska preview (not yet a persistent Zoo save).
 * Screen and callbacks are owned by the sole LVGL task.
 */
#pragma once
#include <stdbool.h>
bool medve_ryska_screen_create(void);
void medve_ryska_screen_open(void);
bool medve_ryska_screen_is_active(void);

#include "lvgl.h"
#include "snn_action_route.h"
/* Return to a custom LVGL screen (lab diagnostics) on back. */
void medve_ryska_screen_open_with_back(lv_obj_t *back_screen);
/* Manual visual preview only: no pet_event, sound or NVS writes. */
bool medve_ryska_screen_preview(const medve_snn_route_t *route);

/* Opt-in one-shot silent neural mimicry; LVGL owner only. */
bool medve_ryska_screen_auto_preview(const medve_snn_route_t *route);
void medve_ryska_screen_clear_neural_preview(void);
