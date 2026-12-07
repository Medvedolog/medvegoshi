/* The 14 Zoo identities: 9 builtins and 5 optional manifests.
 * Order and names checked against the Python sources in host CI.
 */
#include "zoo_catalog.h"
#include <string.h>

static const medve_zoo_pet_t pets[MEDVE_ZOO_PET_COUNT] = {
    {"capi",       "Капи",       false},
    {"elefante",   "Слон",       false},
    {"pato",       "Совёнка",    false},
    {"polvo",      "Осьминог",   false},
    {"calopsita",  "Попугай",    false},
    {"cachorro",   "Карамелька", false},
    {"gato",       "Кот",        false},
    {"et",         "Пришелец",   false},
    {"sapinho",    "Лягушонок",  false},
    {"pip",        "Пип",        true},
    {"girafa",     "Жирафик",    false},
    {"bjorni",     "Бйорни",     false},
    {"ryska",      "Рыська",     false},
    {"fennec",     "Фенек",      false},
};

_Static_assert(sizeof(pets) / sizeof(pets[0]) == MEDVE_ZOO_PET_COUNT,
               "Zoo count must match native registry");

size_t medve_zoo_count(void)
{
    return sizeof(pets) / sizeof(pets[0]);
}

const medve_zoo_pet_t *medve_zoo_at(size_t index)
{
    return index < medve_zoo_count() ? &pets[index] : NULL;
}

const medve_zoo_pet_t *medve_zoo_find(const char *id)
{
    if (!id) return NULL;
    for (size_t i = 0; i < medve_zoo_count(); ++i)
        if (strcmp(pets[i].id, id) == 0) return &pets[i];
    return NULL;
}
