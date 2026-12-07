/* Host tests: exact mapping, bounds, no health invention or writes. */
#include "pet_hud.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    pet_t p = {0};
    medve_pet_hud_t out = {1, 2, 3, 4};
    assert(!medve_pet_hud_read(NULL, &out));
    assert(!medve_pet_hud_read(&p, NULL));
    assert(out.food == 1 && out.fun == 2 && out.love == 4);
    p.food = 0.25f;
    p.fun = 0.769f;
    p.energy = 1.0f;
    p.love = 0.051f;
    pet_t before = p;
    assert(medve_pet_hud_read(&p, &out));
    assert(out.food == 25 && out.fun == 77);
    assert(out.energy == 100 && out.love == 5);
    assert(memcmp(&before, &p, sizeof(p)) == 0);

    p.food = -50.0f;
    p.fun = 3.0f;
    p.energy = NAN;
    p.love = INFINITY;
    assert(medve_pet_hud_read(&p, &out));
    assert(out.food == 0 && out.fun == 100);
    assert(out.energy == 0 && out.love == 0);
    puts("Native HUD: 4 real pet_t needs, bounds and purity OK");
    return 0;
}
