/* Simulated owner identities verify that learned states cannot mix. */
#include "snn_pet_brain_route.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    int pip=17,ryska=29;
    void *chosen=NULL;
    medve_snn_pet_source_t source=MEDVE_SNN_PET_NONE;
    assert(medve_snn_pet_brain_route(MEDVE_SNN_PET_NONE,MEDVE_SNN_PET_PIP,
                                    &pip,&ryska,true,&chosen,&source));
    assert(chosen==&pip && source==MEDVE_SNN_PET_PIP);
    assert(medve_snn_pet_brain_route(MEDVE_SNN_PET_NONE,MEDVE_SNN_PET_RYSKA,
                                    &pip,&ryska,true,&chosen,&source));
    assert(chosen==&ryska && source==MEDVE_SNN_PET_RYSKA);
    assert(medve_snn_pet_brain_route(MEDVE_SNN_PET_PIP,MEDVE_SNN_PET_RYSKA,
                                    &pip,&ryska,true,&chosen,&source));
    assert(chosen==&pip && source==MEDVE_SNN_PET_PIP);
    assert(medve_snn_pet_brain_route(MEDVE_SNN_PET_RYSKA,MEDVE_SNN_PET_PIP,
                                    &pip,&ryska,true,&chosen,&source));
    assert(chosen==&ryska && source==MEDVE_SNN_PET_RYSKA);
    void *last=chosen;medve_snn_pet_source_t old=source;
    assert(!medve_snn_pet_brain_route(MEDVE_SNN_PET_RYSKA,MEDVE_SNN_PET_RYSKA,
                                     &pip,NULL,true,&chosen,&source));
    assert(chosen==last&&source==old);
    assert(!medve_snn_pet_brain_route((medve_snn_pet_source_t)99,MEDVE_SNN_PET_PIP,
                                     &pip,&ryska,true,&chosen,&source));
    assert(chosen==last&&source==old);
    assert(!medve_snn_pet_brain_route(MEDVE_SNN_PET_NONE,MEDVE_SNN_PET_NONE,
                                     &pip,&ryska,true,&chosen,&source));
    assert(!medve_snn_pet_brain_route(MEDVE_SNN_PET_PIP,MEDVE_SNN_PET_PIP,
                                     NULL,&ryska,true,&chosen,&source));
    assert(!medve_snn_pet_brain_route(MEDVE_SNN_PET_PIP,MEDVE_SNN_PET_PIP,
                                     &pip,&ryska,true,NULL,&source));
    assert(!medve_snn_pet_brain_route(MEDVE_SNN_PET_PIP,MEDVE_SNN_PET_PIP,
                                     &pip,&ryska,true,&chosen,NULL));
    /* Backwards-compatible LAB uses one brain, but still tags source. */
    assert(medve_snn_pet_brain_route(MEDVE_SNN_PET_RYSKA,MEDVE_SNN_PET_PIP,
                                    &pip,NULL,false,&chosen,&source));
    assert(chosen==&pip&&source==MEDVE_SNN_PET_RYSKA);
    for(int i=0;i<20000;i++){
        medve_snn_pet_source_t pet=(i&1)?MEDVE_SNN_PET_RYSKA:MEDVE_SNN_PET_PIP;
        assert(medve_snn_pet_brain_route(pet,MEDVE_SNN_PET_PIP,
                                        &pip,&ryska,true,&chosen,&source));
        assert(source==pet);
        if(pet==MEDVE_SNN_PET_PIP)(*(int*)chosen)++;
        else (*(int*)chosen)--;
    }
    assert(pip==10017&&ryska==-9971);
    puts("OK: 20000 routed owner events, strictly distinct learning, missing Ryska fail-closed");
    return 0;
}
