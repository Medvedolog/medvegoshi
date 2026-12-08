/* Advance the original Pip simulation only by monotonic runtime. A trusted
 * clock can align the daily schedule without inventing powered-off time,
 * changing the wire format or shifting any absolute pet deadlines. */
#pragma once
#include "pet.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int64_t opened_us, saved_second;
    int phase_minutes;
    bool clock_seen;
} medve_pip_clock_t;

static inline bool medve_pip_clock_init(medve_pip_clock_t *c,int64_t started_us,
                                        int64_t saved_second)
{
    if(!c || started_us<0 || saved_second<=0)return false;
    *c=(medve_pip_clock_t){.opened_us=started_us,.saved_second=saved_second};
    return true;
}
static inline int64_t medve_pip_clock_second(const medve_pip_clock_t *c,int64_t now_us)
{
    if(!c || now_us<c->opened_us || c->opened_us<0 || c->saved_second<=0)return 0;
    const int64_t elapsed=(now_us-c->opened_us)/INT64_C(1000000);
    if(elapsed>INT64_MAX-c->saved_second)return 0;
    return c->saved_second+elapsed;
}
static inline bool medve_pip_clock_align(medve_pip_clock_t *c,int64_t now_us,
                                         bool valid,unsigned hour,unsigned minute)
{
    const int64_t sim=medve_pip_clock_second(c,now_us);
    if(!sim || !valid || hour>=24 || minute>=60)return false;
    int shift=(int)(hour*60+minute)-(int)(sim/60%1440)-c->phase_minutes;
    shift%=1440;
    if(shift>=720)shift-=1440;
    if(shift< -720)shift+=1440;
    /* The wall clock and uptime are read separately on either side of a
     * second boundary. Do not bounce by one minute around that boundary. */
    if(c->clock_seen && shift>=-1 && shift<=1)return false;
    /* Keep a bounded representation even after repeated date changes.
     * Moving by 24h would change the model's day number unnecessarily:
     * use a broad bound and simply stop relabeling farther away. */
    if(c->phase_minutes+shift< -4320 || c->phase_minutes+shift>4320)return false;
    c->phase_minutes+=shift;
    c->clock_seen=true;
    return true;
}
static inline bool medve_pip_clock_advance(const medve_pip_clock_t *c,pet_t *p,int64_t now_us)
{
    const int64_t aim=medve_pip_clock_second(c,now_us);
    if(!p || p->last<=0 || aim<=p->last || aim>INT64_MAX-INT64_C(259200))return false;
    const bool asleep=p->asleep;
    pet_update(p,aim,c->phase_minutes);
    return p->asleep!=asleep;
}
