#include "audio_mic_consent.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    medve_mic_consent_t s={0};
    assert(!medve_mic_consent_set(NULL,true));
    assert(!medve_mic_consent_set(&s,false));
    assert(!medve_mic_consent_requires_rearm(&s,0));
    assert(medve_mic_consent_set(&s,true));
    assert(s.requested&&s.generation==1);
    assert(!medve_mic_consent_set(&s,true));
    assert(s.generation==1);
    /* Both requests between audio-owner polls must still force rearm. */
    const uint32_t previously_seen=s.generation;
    assert(medve_mic_consent_set(&s,false));
    assert(medve_mic_consent_set(&s,true));
    assert(s.requested);
    assert(medve_mic_consent_requires_rearm(&s,previously_seen));
    assert(s.generation==3);
    for(unsigned i=0;i<20000u;++i){
        uint32_t old=s.generation;
        bool next=!s.requested;
        assert(medve_mic_consent_set(&s,next));
        assert(s.generation==old+1);
        assert(medve_mic_consent_requires_rearm(&s,old));
        assert(!medve_mic_consent_requires_rearm(&s,s.generation));
        assert(!medve_mic_consent_set(&s,next));
    }
    puts("OK: 20000 rapid consent transitions, idempotent duplicate requests, stale epoch");
    return 0;
}
