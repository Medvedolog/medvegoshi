/* Host tests: all six source scenery phases and safe compositing. */
#include "game_scene.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { W=220,H=176 };
static uint16_t scene[W*H],other[W*H];
static unsigned nonzero(void){
    unsigned n=0;
    for(unsigned i=0;i<W*H;i++)n+=(scene[i]!=0);
    return n;
}
int main(void)
{
    assert(medve_scene_current()==MEDVE_SCENE_DAY);
    for(int p=0;p<MEDVE_SCENE_PHASE_COUNT;p++){
        assert(medve_scene_name((medve_scene_phase_t)p));
        assert(medve_scene_render(scene,W,H,(medve_scene_phase_t)p,5000));
        assert(nonzero()==W*H);
    }
    assert(medve_scene_render(scene,W,H,MEDVE_SCENE_DAY,5000));
    uint16_t day=scene[0];
    assert(medve_scene_render(scene,W,H,MEDVE_SCENE_NIGHT,5000));
    assert(scene[0]!=day);
    assert(!medve_scene_render(scene,0,H,MEDVE_SCENE_DAY,0));
    assert(!medve_scene_render(scene,W,H,MEDVE_SCENE_PHASE_COUNT,0));
    assert(!medve_scene_render(NULL,W,H,MEDVE_SCENE_DAY,0));
    medve_scene_set(MEDVE_SCENE_NIGHT);
    medve_scene_next(1);
    assert(medve_scene_current()==MEDVE_SCENE_NIGHT_LATE);
    medve_scene_next(-1);
    assert(medve_scene_current()==MEDVE_SCENE_NIGHT);
    medve_scene_set(MEDVE_SCENE_DAY);
    assert(medve_scene_current()==MEDVE_SCENE_DAY);
    assert(medve_scene_render(scene,W,H,MEDVE_SCENE_DAY,5000));
    memset(other,0,sizeof(other));
    other[0]=0xffff;
    assert(medve_scene_compose(other,scene,W,H));
    assert(other[0]==0xffff);
    assert(other[1]==scene[1]);
    assert(!medve_scene_compose(other,other,W,H));
    assert(!medve_scene_compose(other,scene,W,0));
    for (int p=0;p<MEDVE_SCENE_PHASE_COUNT;++p) {
        assert(medve_scene_explore(scene,W,H,(medve_scene_phase_t)p,5000,0));
        assert(medve_scene_explore(other,W,H,(medve_scene_phase_t)p,5000,123));
        assert(memcmp(scene,other,sizeof scene)!=0 && nonzero()==W*H);
    }
    assert(medve_scene_explore(scene,W,H,MEDVE_SCENE_DAY,5000,UINT32_MAX));
    assert(!medve_scene_explore(scene,W,0,MEDVE_SCENE_DAY,0,0));
    puts("Native scene: six original palettes, landscape and zero-alpha compose OK");
    return 0;
}
