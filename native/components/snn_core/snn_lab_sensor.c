#include "snn_lab_sensor.h"
#include <limits.h>
#include <string.h>

void medve_snn_lab_sensor_init(medve_snn_lab_sensor_t *s)
{
    if(!s)return;
    memset(s,0,sizeof(*s));
    s->last_touch_ms=-1;
    s->press_started_ms=-1;
    s->pending_region=-1;
    s->pending_type=-1;
}
void medve_snn_lab_sensor_touch(medve_snn_lab_sensor_t *s,
                                bool pressed,int32_t x,int32_t y,
                                int64_t now)
{
    (void)x;
    if(!s||now<0)return;
    if(pressed&&!s->pressed){
        s->press_started_ms=now;
        s->last_touch_ms=now;
        s->has_press=true;
        /* Real board has 240x320 touch; game canvas at y25..202.
           Region 0=body/canvas, 1=outside. No invented proximity. */
        s->pressed_region=y>=25&&y<=202?0:1;
        s->taps[s->write_at]=now;
        s->write_at=(uint8_t)((s->write_at+1)%
                              MEDVE_SNN_LAB_TOUCH_HISTORY);
        if(s->count<MEDVE_SNN_LAB_TOUCH_HISTORY)++s->count;
    }
    if(!pressed&&s->pressed&&s->has_press){
        s->pending_region=s->pressed_region;
        s->pending_type=(now-s->press_started_ms>=750)?1:0;
        s->last_touch_ms=now;
    }
    s->pressed=pressed;
}
bool medve_snn_lab_sensor_sample(medve_snn_lab_sensor_t *s,
                                 int64_t now,medve_snn_sample_t *out)
{
    if(!s||!out||now<0)return false;
    medve_snn_sample_t result={0};
    result.senses.minute=(int32_t)((now/60000)%1440);
    /* LAB-ONLY clock is monotonic uptime, NOT real local time;
       weekdays, night, battery, sound, IMU and weather are unknown.
       The neutral surrogate values are intentionally visible in UI. */
    result.senses.weekend=false;
    result.senses.night=false;
    result.senses.battery=100;
    result.senses.charging=false;
    result.senses.sound_level=0;
    result.senses.sound_event=-1;
    result.senses.movement=-1;
    result.senses.orientation=0;
    result.senses.touch_region=s->pending_region;
    result.senses.touch_type=s->pending_type;
    result.senses.weather=-1;
    result.senses.has_temperature=false;
    result.senses.other=0;
    result.senses.response=-1;
    result.senses.last_action=0;
    result.senses.seconds_no_touch=0;
    if(s->last_touch_ms>=0&&now>=s->last_touch_ms){
        const int64_t secs=(now-s->last_touch_ms)/1000;
        result.senses.seconds_no_touch=secs>INT32_MAX?INT32_MAX:
                                      (int32_t)secs;
    }
    int32_t count=0;
    for(size_t i=0;i<s->count;++i)
        if(now>=s->taps[i]&&now-s->taps[i]<60000)++count;
    result.senses.touches_60s=count;
    *out=result;
    s->pending_region=-1;
    s->pending_type=-1;
    return true;
}
