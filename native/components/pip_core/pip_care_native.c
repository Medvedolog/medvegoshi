/* Source-faithful native Pip care and sleep/wake mapping.
 * In particular, do NOT replace PET_FEED/PET_PLAY results with "happy":
 * original Pip visibly refuses play when exhausted, and reacts to
 * overfeeding with nausea / disgust.
 */
#include "pip_care_native.h"
#include "moods.h"
#include "voice.h"

static void wake(pet_t *pet,medve_pip_care_result_t *next)
{
    if (!pet->asleep) { next->changed=false; return; }
    next->mood=pet_event(pet,PET_WAKE);
    next->voice=next->mood==PIP_INDIGNANT ||
                next->mood==PIP_ANNOYED ? VOICE_GROWL : VOICE_OH;
}

bool medve_pip_care_apply(pet_t *pet, medve_pip_care_action_t action,
                          medve_pip_care_result_t *result)
{
    if(!pet||!result||action<MEDVE_PIP_CARE_STROKE||
       action>MEDVE_PIP_CARE_WAKE)return false;
    medve_pip_care_result_t next={.mood=-1,.voice=-1,
                                   .changed=true,.asleep=pet->asleep};
    switch(action){
    case MEDVE_PIP_CARE_STROKE:
        (void)pet_event(pet,PET_STROKE);
        next.mood=PIP_LOVE;       /* original event returns -1 */
        next.voice=VOICE_LOVE;
        break;
    case MEDVE_PIP_CARE_FEED:
        next.mood=pet_event(pet,PET_FEED);
        next.voice=(next.mood==PIP_NAUSEOUS||
                    next.mood==PIP_DISGUSTED)?VOICE_BURP:VOICE_NOM;
        break;
    case MEDVE_PIP_CARE_PLAY:
        /* Upstream PET_PLAY guards energy but not sleep. Native play is
         * a user action for an awake pet; never alter a sleeping pet. */
        if(pet->asleep){
            next.mood=PIP_ASLEEP;
            next.changed=false;
            break;
        }
        next.mood=pet_event(pet,PET_PLAY);
        next.changed=next.mood!=PIP_NO;
        next.voice=next.changed?VOICE_HAPPY:VOICE_HMPH;
        break;
    case MEDVE_PIP_CARE_POKE:
        (void)pet_event(pet,PET_POKE);
        next.mood=PIP_SURPRISED; /* poke returns -1; underlying annoy persists */
        next.voice=VOICE_POKE;
        break;
    case MEDVE_PIP_CARE_BED_TOGGLE:
        if(pet->asleep) wake(pet,&next);
        else{
            (void)pet_event(pet,PET_SLEEP);
            next.mood=PIP_ASLEEP;
            next.voice=VOICE_YAWN;
        }
        break;
    case MEDVE_PIP_CARE_WAKE:
        wake(pet,&next);
        break;
    default:
        return false;
    }
    next.asleep=pet->asleep;
    *result=next;
    return true;
}
