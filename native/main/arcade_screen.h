#pragma once
#include "lvgl.h"
/* HOME owns frame transport. Games use LVGL objects, no extra pixel buffer. */
void medve_arcade_open(lv_obj_t *home);
