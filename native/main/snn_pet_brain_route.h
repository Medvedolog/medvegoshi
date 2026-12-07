/* N4F5: portable source-to-Cerebro owner routing.
 * In dual mode never fall back from a missing Ryska owner to Pip:
 * an allocation failure must not silently mix learning memories.
 * No malloc, FreeRTOS, LVGL, flash, or platform references.
 */
#pragma once
#include "snn_pet_scope.h"
#include <stdbool.h>

static inline bool medve_snn_pet_brain_route(
    medve_snn_pet_source_t requested,
    medve_snn_pet_source_t selected,
    void *pip_brain, void *ryska_brain, bool dual,
    void **chosen, medve_snn_pet_source_t *tag)
{
    if(!chosen||!tag||!pip_brain)return false;
    const medve_snn_pet_source_t pet=
        requested==MEDVE_SNN_PET_NONE?selected:requested;
    if(pet!=MEDVE_SNN_PET_PIP && pet!=MEDVE_SNN_PET_RYSKA)
        return false;
    void *candidate=(pet==MEDVE_SNN_PET_RYSKA && dual)
                    ?ryska_brain:pip_brain;
    if(!candidate)return false;
    *chosen=candidate;
    *tag=pet;
    return true;
}
