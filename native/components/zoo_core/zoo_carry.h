/* Original Vida colo/fall/landing geometry, independent of LVGL and saves.
 * Motion is display state only. It never directly changes care or rewards. */
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

typedef enum { MEDVE_CARRY_IDLE, MEDVE_CARRY_HELD, MEDVE_CARRY_FALL, MEDVE_CARRY_LAND } medve_carry_phase_t;
typedef struct {
    medve_carry_phase_t phase;
    int64_t at,last_drag,shake_until,reverse_at[3];
    int x,y,ox,oy,direction;
    unsigned reversals;
    double initial_dy,shake_amp;
    bool spoke;
} medve_zoo_carry_t;
typedef struct { double x,dy,sx,sy; bool speak,fright,flip,shaking; } medve_carry_pose_t;

static inline int medve_carry_clamp(int x,int lo,int hi)
{ return x<lo?lo:x>hi?hi:x; }
static inline bool medve_carry_begin(medve_zoo_carry_t *s,int64_t now,int16_t x,int16_t feet,
                                    int16_t px,int16_t py)
{
    if(!s || now<0 || now>INT64_MAX-300 || s->phase==MEDVE_CARRY_HELD)return false;
    *s=(medve_zoo_carry_t){.phase=MEDVE_CARRY_HELD,.at=now,.last_drag=now,.x=px,.y=py,.ox=x-px,.oy=feet-py};
    return true;
}
static inline void medve_carry_drag(medve_zoo_carry_t *s,int64_t now,int16_t x,int16_t y)
{
    if(!s || s->phase!=MEDVE_CARRY_HELD || now<s->last_drag || now>INT64_MAX-300)return;
    const int dx=x-s->x;
    s->x=x;s->y=y;s->last_drag=now;
    while(s->reversals && now-s->reverse_at[0]>=700) {
        for(unsigned j=1;j<s->reversals;++j)s->reverse_at[j-1]=s->reverse_at[j];
        --s->reversals;
    }
    const int direction=dx>2?1:dx< -2?-1:0;
    if(direction && s->direction && direction!=s->direction) {
        if(s->reversals==3) {
            s->reverse_at[0]=s->reverse_at[1];
            s->reverse_at[1]=s->reverse_at[2];
            s->reversals=2;
        }
        s->reverse_at[s->reversals++]=now;
    }
    if(direction)s->direction=direction;
    if(s->reversals>=3) {
        const double amplitude=fmin(1.5,fabs((double)dx)/8.0+0.6);
        s->shake_amp=fmax(now<s->shake_until?s->shake_amp*0.9:0.0,amplitude);
        s->shake_until=now+300;
    }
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
        p.shaking=now<s->shake_until;
        if(p.shaking) {
            p.x+=sin((double)now/28.0)*5.0*s->shake_amp;
            p.flip=sin((double)now/56.0)<=0;
        }
        p.speak=!s->spoke && dt>900 && !p.shaking;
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
