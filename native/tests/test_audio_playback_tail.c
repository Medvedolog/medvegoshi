#include "audio_playback_tail.h"
#include <assert.h>

int main(void)
{
    /* Queued is not yet on-wire. Test every initial voice occupancy. */
    for (unsigned queued = 0; queued <= MEDVE_SPEAKER_DMA_CAPACITY; ++queued) {
        unsigned pending = queued;
        for (unsigned n = 0; n < MEDVE_SPEAKER_DRAIN_BLOCKS; ++n)
            pending = pending > MEDVE_SPEAKER_RENDER_FRAMES ?
                pending - MEDVE_SPEAKER_RENDER_FRAMES : 0;
        assert(pending == 0);
    }
    assert((MEDVE_SPEAKER_DRAIN_BLOCKS - 1) * MEDVE_SPEAKER_RENDER_FRAMES <
           MEDVE_SPEAKER_DMA_CAPACITY);
    assert(MEDVE_SPEAKER_DMA_CAPACITY == 1440);
    return 0;
}
