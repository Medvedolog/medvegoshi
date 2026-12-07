#include "snn_auto_gate.h"
#include <string.h>

/* Safe visual repertoire until sensor provenance is validated.
 * No inferred battery, sleep, weather, microphone or IMU reactions. */
static bool allowed_visual(const char *movement)
{
    if(!movement)return false;
    const char *const safe[]={
        "olhar","rir","comemorar","pular","andar",
        "dancar","girar","chegarPerto"
    };
    for(size_t i=0;i<sizeof(safe)/sizeof(safe[0]);++i)
        if(strcmp(movement,safe[i])==0)return true;
    return false;
}
void medve_snn_auto_gate_start(medve_snn_auto_gate_t *gate,
                               int64_t now_ms)
{
    if(!gate)return;
    *gate=(medve_snn_auto_gate_t){0};
    gate->activated_ms=now_ms;
}
bool medve_snn_auto_prepare(medve_snn_auto_gate_t *gate,size_t action,
                             int64_t decision_ms,int64_t owner_event_ms,
                             int64_t now_ms,bool lab_active,
                             bool auto_enabled,medve_snn_route_t *out)
{
    if(!gate||!out||!lab_active||!auto_enabled||
       gate->activated_ms<0||owner_event_ms<gate->activated_ms||
       decision_ms<owner_event_ms||now_ms<decision_ms||
       now_ms<owner_event_ms||
       now_ms-owner_event_ms<2500||
       now_ms-owner_event_ms>8000||
       now_ms-decision_ms>1750||
       (gate->has_shown &&
        (owner_event_ms<=gate->last_event_ms||
         decision_ms<=gate->last_decision_ms||
         now_ms<gate->last_display_ms||
         now_ms-gate->last_display_ms<15000)))
        return false;
    medve_snn_route_t cue;
    if(!medve_snn_route_build(action,false,&cue)||
       !allowed_visual(cue.source_movement)||
       cue.pose==MEDVE_SNN_POSE_NONE)return false;
    cue.voice=MEDVE_SNN_VOICE_NONE;
    cue.duration_ms=1200;
    *out=cue;
    gate->last_event_ms=owner_event_ms;
    gate->last_decision_ms=decision_ms;
    gate->last_display_ms=now_ms;
    gate->has_shown=true;
    return true;
}
