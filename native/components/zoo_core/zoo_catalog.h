/* Native, stable Zoo identity catalogue. IDs match zoo/registry.py.
 * Showing an animal does not imply its native game has been ported.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

enum { MEDVE_ZOO_PET_COUNT = 14 };

typedef struct {
    const char *id;       /* stable save key */
    const char *name_ru;  /* canonical visible name */
    bool playable;        /* dedicated app; other IDs use shared adult Zoo */
} medve_zoo_pet_t;

size_t medve_zoo_count(void);
const medve_zoo_pet_t *medve_zoo_at(size_t index);
const medve_zoo_pet_t *medve_zoo_find(const char *id);
