/* Original Vida colo/fall/landing geometry, independent of LVGL and saves.
 * Motion is display state only. It never directly changes care or rewards. */
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

typedef enum { MEDVE_CARRY_IDLE, MEDVE_CARRY_HELD, MEDVE_CARRY_FALL, MEDVE_CARRY_LAND } medve_carry_phase_t;
typedef struct {
    medve_carry_phase_t phase;
    int64_t at;
    int x,y,ox,oy;
    double initial_dy;
    bool spoke;
} medve_zoo_carry_t;
typedef struct { double x,dy,sx,sy; bool speak,fright; } medve_carry_pose_t;

static inline int medve_carry_clamp(int x,int lo,int hi)
{ return x<lo?lo:x>hi?hi:x; }
static inline bool medve_carry_begin(medve_zoo_carry_t *s,int64_t now,int16_t x,int16_t feet,
                                    int16_t px,int16_t py)
{
    if(!s || now<0 || s->phase==MEDVE_CARRY_HELD)return false;
    *s=(medve_zoo_carry_t){.phase=MEDVE_CARRY_HELD,.at=now,.x=px,.y=py,.ox=x-px,.oy=feet-py};
    return true;
}
static inline void medve_carry_drag(medve_zoo_carry_t *s,int16_t x,int16_t y)
{
    if(s && s->phase==MEDVE_CARRY_HELD){s->x=x;s->y=y;}
}
static inline void medve_carry_cancel(medve_zoo_carry_t *s)
{ if(s)s->phase=MEDVE_CARRY_IDLE; }
static inline bool medve_carry_release(medve_zoo_carry_t *s,int64_t now,int floor_y,int *placed_x)
{
    if(!s || !placed_x || s->phase!=MEDVE_CARRY_HELD || now<s->at)return false;
    *placed_x=s->x=medve_carry_clamp(s->x+s->ox,40,165);
    s->initial_dy=fmin(0.0,(double)s->y+s->oy-floor_y);
    s->phase=s->initial_dy < -4.0?MEDVE_CARRY_FALL:MEDVE_CARRY_LAND;
    s->at=now;
    return true;
}
static inline void medve_carry_advance(medve_zoo_carry_t *s,int64_t now)
{
    if(!s || now<s->at)return;
    const double dt=(double)(now-s->at);
    if(s->phase==MEDVE_CARRY_FALL && s->initial_dy+0.0012*dt*dt>=0.0) {
        s->phase=MEDVE_CARRY_LAND;
        s->at=now;
    } else if(s->phase==MEDVE_CARRY_LAND && dt>=700) {
        s->phase=MEDVE_CARRY_IDLE;
    }
}
static inline bool medve_carry_pose(medve_zoo_carry_t *s,int64_t now,int floor_y,medve_carry_pose_t *out)
{
    if(!s || !out || now<s->at || s->phase==MEDVE_CARRY_IDLE)return false;
    const double dt=(double)(now-s->at);
    medve_carry_pose_t p={.x=s->x,.fright=true};
    switch(s->phase) {
    case MEDVE_CARRY_HELD:
        p.x=medve_carry_clamp(s->x+s->ox,24,216);
        p.dy=fmin(0.0,(double)s->y+s->oy-floor_y)-fabs(sin((double)now/180.0));
        p.sx=0.95;p.sy=1.07;
        p.speak=!s->spoke && dt>900;
        if(p.speak)s->spoke=true;
        break;
    case MEDVE_CARRY_FALL:
        p.dy=fmin(0.0,s->initial_dy+0.0012*dt*dt);p.sx=0.96;p.sy=1.05;
        break;
    case MEDVE_CARRY_LAND: {
        const double k=fmax(0.0,fmin(1.0,(dt/700.0-0.3)/0.7));
        const double ez=k*k*(3.0-2.0*k);
        p.sy=0.82+0.18*ez;p.sx=1.15-0.15*ez;p.fright=dt<420;
        break;
    }
    default:return false;
    }
    *out=p;
    return true;
}
