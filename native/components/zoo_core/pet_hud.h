/* Native game HUD values derived from the genuine Pip-KeyPet pet_t.
 * The original MicroPython HUD had health; the C pet model does NOT.
 * Fourth gauge is affection (love), never fictitious health.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "pet.h"

typedef struct {
    uint8_t food, fun, energy, love;
} medve_pet_hud_t;

bool medve_pet_hud_read(const pet_t *state, medve_pet_hud_t *out);
