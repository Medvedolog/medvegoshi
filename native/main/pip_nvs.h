/* Persist native Pip state with ESP-IDF NVS (fresh profile only).
 * Uses versioned MGP1 + CRC from pip_save.c, not raw pet_t.
 */
#pragma once
#include <stdbool.h>
#include "pet.h"
typedef enum {
    MEDVE_PIP_SAVE_UNAVAILABLE = 0,
    MEDVE_PIP_SAVE_EMPTY,
    MEDVE_PIP_SAVE_VALID,
    MEDVE_PIP_SAVE_INVALID
} medve_pip_save_status_t;

/* A corrupt or unreadable existing record is NEVER treated as a fresh pet. */
medve_pip_save_status_t medve_pip_nvs_load_status(pet_t *state);
bool medve_pip_nvs_load(pet_t *state);
bool medve_pip_nvs_save(const pet_t *state);

/* True only after fresh-layout verification and successful NVS init. */
bool medve_pip_nvs_available(void);
