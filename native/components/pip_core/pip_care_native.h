/* N2 gameplay adapter for unmodified original Pip-KeyPet pet.c.
 * Translate genuine event results to the native UI/voice layer.
 * No LVGL, FreeRTOS, Flash or fake hardware values.
 */
#pragma once
#include <stdbool.h>
#include "pet.h"

typedef enum {
    MEDVE_PIP_CARE_STROKE=0,
    MEDVE_PIP_CARE_FEED,
    MEDVE_PIP_CARE_PLAY,
    MEDVE_PIP_CARE_POKE,
    MEDVE_PIP_CARE_BED_TOGGLE,
} medve_pip_care_action_t;

typedef struct {
    int mood;       /* actual upstream pet_event result or visual fallback */
    int voice;      /* genuine Pip voice enum, -1 if muted */
    bool changed;   /* false if play was refused (asleep or too tired) */
    bool asleep;    /* actual pet_t.asleep after event */
} medve_pip_care_result_t;

/* A rejected action or NULL never modifies either the pet or result. */
bool medve_pip_care_apply(pet_t *pet, medve_pip_care_action_t action,
                          medve_pip_care_result_t *result);
