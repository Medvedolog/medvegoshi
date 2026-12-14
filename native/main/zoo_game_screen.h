/* Shared on-device adult-care screen for the source Zoo actors. */
#pragma once
#include <stdbool.h>
#include "lvgl.h"
#include "zoo_catalog.h"

typedef enum {
    MEDVE_ZOO_OPEN_UNAVAILABLE,
    MEDVE_ZOO_OPEN_OK,
    MEDVE_ZOO_OPEN_NEEDS_CLOCK,
    MEDVE_ZOO_OPEN_SURPRISE_PENDING,
    MEDVE_ZOO_OPEN_NO_EMPTY_SLOTS,
} medve_zoo_open_result_t;

medve_zoo_open_result_t medve_zoo_game_open(const medve_zoo_pet_t *animal, lv_obj_t *back);

medve_zoo_open_result_t medve_zoo_game_surprise_open(lv_obj_t *back);
