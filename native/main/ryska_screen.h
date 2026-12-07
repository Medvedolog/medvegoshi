/* Native interactive Ryska preview (not yet a persistent Zoo save).
 * Screen and callbacks are owned by the sole LVGL task.
 */
#pragma once
#include <stdbool.h>
bool medve_ryska_screen_create(void);
void medve_ryska_screen_open(void);
