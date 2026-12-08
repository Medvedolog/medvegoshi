#include "zoo_sfx.h"
#include "zoo_explore.h"

#include "zoo_sfx_data.inc"

bool medve_zoo_sfx_valid(unsigned events)
{
    const unsigned gestures=MEDVE_EXPLORE_JUMP|MEDVE_EXPLORE_AUTO;
    return events && !(events&~(gestures|MEDVE_EXPLORE_COIN)) && (events&gestures)!=gestures;
}

size_t medve_zoo_sfx_clips(unsigned events,medve_zoo_clip_t clips[2])
{
    if (!clips || !medve_zoo_sfx_valid(events)) return 0;
    size_t n=0;
#define CLIP(p) (medve_zoo_clip_t){p,sizeof(p)/sizeof((p)[0])}
    if (events&MEDVE_EXPLORE_JUMP) clips[n++]=CLIP(zoo_jump);
    if (events&MEDVE_EXPLORE_AUTO) clips[n++]=CLIP(zoo_auto);
    if (events&MEDVE_EXPLORE_COIN) clips[n++]=CLIP(zoo_coin);
#undef CLIP
    return n;
}
