#include "zoo_sfx.h"
#include "zoo_explore.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    medve_zoo_clip_t set[2], separate[4];
    assert(medve_zoo_sfx_clips(MEDVE_EXPLORE_JUMP,separate)==1);
    assert(medve_zoo_sfx_clips(MEDVE_EXPLORE_AUTO,separate+1)==1);
    assert(medve_zoo_sfx_clips(MEDVE_EXPLORE_COIN,separate+2)==1);
    assert(separate[0].frames==1840 && separate[1].frames==1835 && separate[2].frames==2113);
    for (unsigned i=0;i<3;++i) {
        const medve_zoo_clip_t *p=&separate[i];
        assert(!p->samples[0]&&!p->samples[p->frames-1]);
        size_t active=0;
        for (size_t j=0;j<p->frames;++j) {
            assert(abs(p->samples[j])<=4096);
            active+=p->samples[j]!=0;
        }
        assert(active>p->frames/10);
    }
    assert(medve_zoo_sfx_clips(MEDVE_EXPLORE_JUMP|MEDVE_EXPLORE_COIN,set)==2);
    assert(set[0].samples==separate[0].samples && set[1].samples==separate[2].samples);
    assert(medve_zoo_sfx_clips(MEDVE_EXPLORE_AUTO|MEDVE_EXPLORE_COIN,set)==2);
    assert(set[0].samples==separate[1].samples && set[1].samples==separate[2].samples);
    assert(!medve_zoo_sfx_clips(MEDVE_EXPLORE_AUTO|MEDVE_EXPLORE_JUMP,set));
    assert(!medve_zoo_sfx_clips(0,set) && !medve_zoo_sfx_clips(0xff,set));
    puts("Zoo SFX: 16kHz capped PCM, three clips, gesture before coin, invalid masks refused");
}
