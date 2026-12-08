/* Native ES3C28P game top sheet, original desenho.py 240x272 palette
 * and "В игру" / "Домой" destinations, shared by Pip, Ryska and the common Zoo.
 * LVGL objects and animation must run on the sole GUI owner task.
 */
#pragma once
#include <stdbool.h>
#include "lvgl.h"
#include "game_scene.h"

typedef struct {
    lv_obj_t *panel, *scrim, *tab, *edge, *scene_name;
    bool open;
    int16_t start_y, start_pos;
    bool dragged;
    void (*leave)(void *);
    void *leave_ctx;
    void (*scene_changed)(void *);
    medve_scene_phase_t (*scene_at)(void *);
} medve_game_drawer_t;

bool medve_game_drawer_create(medve_game_drawer_t *drawer, lv_obj_t *page,
                              void (*leave)(void *), void *context);
void medve_game_drawer_reset(medve_game_drawer_t *drawer);
bool medve_game_drawer_busy(const medve_game_drawer_t *drawer);
