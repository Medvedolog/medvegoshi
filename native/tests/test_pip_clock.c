#include "pip_clock.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>

int main(void)
{
    medve_pip_clock_t c={0};
    const int64_t epoch=INT64_C(1780000000), boot=INT64_C(2000000);
    assert(!medve_pip_clock_init(&c,-1,epoch));
    for(unsigned phase=0;phase<1440;++phase)
        for(unsigned wanted=0;wanted<1440;wanted+=17) {
            const int64_t fake=epoch+(int64_t)phase*60;
            assert(medve_pip_clock_init(&c,boot,fake));
            assert(!medve_pip_clock_align(&c,boot,false,13,44) && c.phase_minutes==0);
            assert(medve_pip_clock_align(&c,boot,true,wanted/60,wanted%60));
            assert(pet_hour(fake,c.phase_minutes)==(int)(wanted/60));
            assert((fake/60+c.phase_minutes)%1440==(int)wanted);
            assert(!medve_pip_clock_align(&c,boot,true,24,0));
            assert(medve_pip_clock_second(&c,boot)==fake);
            assert(medve_pip_clock_second(&c,boot+999999)==fake);
            assert(medve_pip_clock_second(&c,boot+1000000)==fake+1);
            assert(!medve_pip_clock_second(&c,boot-1));
        }
    assert(medve_pip_clock_init(&c,boot,epoch));
    assert(medve_pip_clock_align(&c,boot,true,12,10));
    pet_t p;
    pet_init(&p,epoch,c.phase_minutes,42);
    p.energy=0.3f;
    const unsigned seed=p.rng;
    assert(!medve_pip_clock_advance(&c,&p,boot-1)&&p.last==epoch && p.rng==seed);
    assert(!medve_pip_clock_advance(&c,&p,boot+1000000) && !p.asleep && p.last==epoch+1);
    /* A large calendar correction advances exactly one monotonic second,
     * but changes the original sleep decision because local time is night. */
    assert(medve_pip_clock_align(&c,boot+2000000,true,23,10));
    assert(p.last==epoch+1 && !p.asleep);
    assert(medve_pip_clock_advance(&c,&p,boot+2000000) && p.asleep && p.last==epoch+2);
    assert(!medve_pip_clock_advance(&c,&p,boot+2000000));
    const float energy=p.energy;
    assert(!medve_pip_clock_advance(&c,&p,boot+62000000) && p.energy>energy);
    pet_t restored=p;
    assert(medve_pip_clock_init(&c,boot,restored.last)); /* cold boot: no wall catch-up */
    assert(!medve_pip_clock_advance(&c,&restored,boot) && restored.last==epoch+62);
    puts("Pip clock: 122,400 local phase checks; monotonic sleep transitions, no clock-jump aging");
    return 0;
}
