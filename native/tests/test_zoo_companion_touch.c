#include "zoo_companion_touch.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    medve_zoo_teach_contact_t s={0};
    for (int body=0;body<=1;++body)
        for (int dt=0;dt<=1200;++dt)
            for (int dx=-6;dx<=6;++dx) {
                assert(medve_zoo_teach_press(&s,44,55,1000,body));
                assert(!medve_zoo_teach_press(&s,44,55,1001,!body));
                medve_zoo_teach_t expected=dx<-5||dx>5?MEDVE_ZOO_TEACH_NONE:
                  dt>=900?(body?MEDVE_ZOO_TEACH_PRAISE:MEDVE_ZOO_TEACH_QUIET):
                  (body?MEDVE_ZOO_TEACH_AFFECTION:MEDVE_ZOO_TEACH_TOUCH);
                assert(medve_zoo_teach_release(&s,44+dx,55,1000+dt)==expected);
                assert(medve_zoo_teach_release(&s,44,55,2000)==MEDVE_ZOO_TEACH_NONE);
            }
    assert(medve_zoo_teach_press(&s,0,0,100,true));
    medve_zoo_teach_move(&s,3,3);
    assert(medve_zoo_teach_release(&s,0,0,1100)==MEDVE_ZOO_TEACH_NONE);
    assert(medve_zoo_teach_press(&s,0,0,1100,true));
    assert(medve_zoo_teach_release(&s,0,0,1099)==MEDVE_ZOO_TEACH_NONE);
    assert(medve_zoo_teach_press(&s,0,0,1100,true));
    medve_zoo_teach_cancel(&s);
    assert(medve_zoo_teach_release(&s,0,0,9999)==MEDVE_ZOO_TEACH_NONE);
    puts("Zoo Companion teaching: 31,226 release cases and drag, cancel, repeated press protections");
    return 0;
}
