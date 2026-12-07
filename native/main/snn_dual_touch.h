/* Physical contact ownership for the two disposable LAB brains.
 * All state is LVGL-owned. No sensor is shared between pet identities. */
#pragma once
#include "snn_lab_sensor.h"
#include "snn_pet_scope.h"

typedef struct {
    medve_snn_lab_sensor_t pip, ryska;
    medve_snn_pet_source_t visible, contact_owner;
    int64_t contact_ms;
    int32_t x, y;
    bool down;
} medve_snn_dual_touch_t;

static inline medve_snn_lab_sensor_t *medve_snn_dual_touch_bank(
    medve_snn_dual_touch_t *s, medve_snn_pet_source_t pet)
{
    if(pet==MEDVE_SNN_PET_PIP)return &s->pip;
    if(pet==MEDVE_SNN_PET_RYSKA)return &s->ryska;
    return NULL;
}

/* Remember the physical level across LAB start/pause. A finger that
 * was already down must lift before the next LAB contact can begin. */
static inline void medve_snn_dual_touch_reset(medve_snn_dual_touch_t *s)
{
    medve_snn_lab_sensor_init(&s->pip);
    medve_snn_lab_sensor_init(&s->ryska);
    s->visible=MEDVE_SNN_PET_NONE;
    s->contact_owner=MEDVE_SNN_PET_NONE;
    s->contact_ms=-1;
}

static inline void medve_snn_dual_touch_read(
    medve_snn_dual_touch_t *s, medve_snn_pet_source_t visible,
    bool down, int32_t x, int32_t y, int64_t ms)
{
    if(ms<0)return;
    medve_snn_lab_sensor_t *bank=medve_snn_dual_touch_bank(s,visible);
    if(!bank)visible=MEDVE_SNN_PET_NONE;
    if(s->visible!=visible){
        medve_snn_lab_sensor_t *old=medve_snn_dual_touch_bank(s,s->visible);
        /* Keep completed touch counts on that pet, but never replay
         * its pending visual/contact cue after leaving that screen. */
        if(old)old->pending_region=old->pending_type=-1;
        s->visible=visible;
        s->contact_owner=MEDVE_SNN_PET_NONE;
    }
    if(down&&!s->down){
        s->contact_owner=visible;
        s->contact_ms=ms;
        s->x=x;
        s->y=y;
    }else if(!down&&s->down){
        /* Commit only a complete press/release on the same screen.
         * Pressing through a screen switch cannot create a new tap. */
        if(bank&&s->contact_owner==visible&&ms>=s->contact_ms){
            medve_snn_lab_sensor_touch(bank,true,s->x,s->y,s->contact_ms);
            medve_snn_lab_sensor_touch(bank,false,x,y,ms);
        }
        s->contact_owner=MEDVE_SNN_PET_NONE;
    }
    s->down=down;
}

static inline bool medve_snn_dual_touch_sample(
    medve_snn_dual_touch_t *s, medve_snn_pet_source_t pet,
    int64_t now, medve_snn_sample_t *sample)
{
    medve_snn_lab_sensor_t *bank=medve_snn_dual_touch_bank(s,pet);
    return bank&&medve_snn_lab_sensor_sample(bank,now,sample);
}
