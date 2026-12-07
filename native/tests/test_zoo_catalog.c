/* Host regression: 14 stable IDs and only real native apps playable. */
#include "zoo_catalog.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *const ids[MEDVE_ZOO_PET_COUNT] = {
    "capi", "elefante", "pato", "polvo", "calopsita", "cachorro",
    "gato", "et", "sapinho", "pip", "girafa", "bjorni", "ryska", "fennec"
};

int main(void)
{
    assert(medve_zoo_count() == MEDVE_ZOO_PET_COUNT);
    assert(medve_zoo_at(MEDVE_ZOO_PET_COUNT) == NULL);
    assert(medve_zoo_find(NULL) == NULL);
    assert(medve_zoo_find("naufrago") == NULL);
    assert(medve_zoo_find("../../flash") == NULL);
    size_t ready = 0;
    for (size_t i = 0; i < medve_zoo_count(); ++i) {
        const medve_zoo_pet_t *pet = medve_zoo_at(i);
        assert(pet && pet->id && pet->name_ru && pet->name_ru[0]);
        assert(strcmp(pet->id, ids[i]) == 0);
        assert(medve_zoo_find(ids[i]) == pet);
        if (pet->playable) {
            assert(strcmp(pet->id, "pip") == 0 ||
                   strcmp(pet->id, "ryska") == 0);
            ++ready;
        }
        for (size_t j = 0; j < i; ++j)
            assert(strcmp(medve_zoo_at(j)->id, pet->id) != 0);
    }
    assert(ready == 2);
    puts("Native Zoo: 14 stable IDs, Pip and Ryska playable, OK");
    return 0;
}
