/* Persist native Pip state with ESP-IDF NVS (fresh profile only).
 * Uses versioned MGP1 + CRC from pip_save.c, not raw pet_t.
 */
#pragma once
#include <stdbool.h>
#include "pet.h"
bool medve_pip_nvs_load(pet_t *state);
bool medve_pip_nvs_save(const pet_t *state);

/* True only after fresh-layout verification and successful NVS init. */
bool medve_pip_nvs_available(void);
