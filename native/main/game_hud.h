/* Shared compact needs tray for Pip and Ryska on 240x320 LVGL 9.
 * Four real C pet_t values; intentionally not a fake health indicator.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#include "pet.h"

typedef struct {
    lv_obj_t *tray;
    lv_obj_t *bars[4];
    int last[4];
} medve_game_hud_t;

/* Parent is a game screen with zero page padding.
 * HUD lives at y=221..250; action buttons must begin below y=252. */
bool medve_game_hud_create(medve_game_hud_t *hud, lv_obj_t *parent);
void medve_game_hud_update(medve_game_hud_t *hud, const pet_t *state);
