/* C11 regression of the exact production UI-owned source guard. */
#include "snn_pet_scope.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
int main(void)
{
    medve_snn_pet_scope_t s;
    medve_snn_pet_scope_reset(&s);
    assert(medve_snn_pet_scope_event_for(&s,MEDVE_SNN_PET_PIP)==-1);
    assert(medve_snn_pet_scope_event_for(&s,MEDVE_SNN_PET_RYSKA)==-1);
    assert(!medve_snn_pet_scope_record(&s,MEDVE_SNN_PET_NONE,100));
    assert(!medve_snn_pet_scope_record(&s,MEDVE_SNN_PET_PIP,-1));
    assert(medve_snn_pet_scope_record(&s,MEDVE_SNN_PET_PIP,100));
    assert(medve_snn_pet_scope_event_for(&s,MEDVE_SNN_PET_PIP)==100);
    assert(medve_snn_pet_scope_event_for(&s,MEDVE_SNN_PET_RYSKA)==-1);
    assert(!medve_snn_pet_scope_record(&s,MEDVE_SNN_PET_RYSKA,99));
    assert(medve_snn_pet_scope_event_for(&s,MEDVE_SNN_PET_PIP)==100);
    assert(medve_snn_pet_scope_record(&s,MEDVE_SNN_PET_RYSKA,101));
    assert(medve_snn_pet_scope_event_for(&s,MEDVE_SNN_PET_PIP)==-1);
    assert(medve_snn_pet_scope_event_for(&s,MEDVE_SNN_PET_RYSKA)==101);
    medve_snn_pet_scope_reset(&s);
    assert(medve_snn_pet_scope_event_for(&s,MEDVE_SNN_PET_RYSKA)==-1);
    /* 20k alternating physical events. Last source always wins. */
    for(int64_t i=0;i<20000;i++){
        medve_snn_pet_source_t current=(i&1)?MEDVE_SNN_PET_RYSKA:
                                             MEDVE_SNN_PET_PIP;
        medve_snn_pet_source_t other=(i&1)?MEDVE_SNN_PET_PIP:
                                           MEDVE_SNN_PET_RYSKA;
        assert(medve_snn_pet_scope_record(&s,current,i));
        assert(medve_snn_pet_scope_event_for(&s,current)==i);
        assert(medve_snn_pet_scope_event_for(&s,other)==-1);
    }
    puts("OK: 20000 cross-pet source switches, stale event and reset protections");
    return 0;
}
