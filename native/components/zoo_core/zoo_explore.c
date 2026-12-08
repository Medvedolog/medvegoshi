#include "zoo_explore.h"
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <string.h>

enum { HOLD_MS=200, TAP_WINDOW_MS=350, MOVE_MS=80, COIN_X=110 };
#define PI 3.14159265358979323846
#define MAX_OFFSET (INT32_MAX-1024)

void medve_explore_init(medve_explore_t *s,int64_t now)
{
    if (!s || now<0) return;
    *s=(medve_explore_t){.last=now,.last_step=now,.last_tap=-1,.jump_at=-1,.count=12};
    for (unsigned i=0;i<12;++i) s->world[i]=180+(int)i*70+(int)(i%3)*22;
}

bool medve_explore_tap(medve_explore_t *s,int64_t now,int32_t x)
{
    if (!s || now<s->last || now<s->last_tap || x<0 || x>=MEDVE_EXPLORE_WIDTH)
        return false;
    const unsigned side=x>=MEDVE_EXPLORE_WIDTH/2;
    if (s->taps[side]<3) ++s->taps[side];
    s->last_tap=now;
    s->last_side=side?1:-1;
    return true;
}

bool medve_explore_step(medve_explore_t *s,int64_t now,const medve_explore_input_t *in,
                        medve_explore_gap_fn gap,void *ctx,unsigned *events)
{
    if (!s || !in || !events || !gap || now<s->last || now<s->last_tap ||
        !s->count || s->count>MEDVE_EXPLORE_COIN_CAP ||
        (in->held && (in->pressed_at<0 || in->pressed_at>now ||
                      in->x<0 || in->x>=MEDVE_EXPLORE_WIDTH))) return false;
    medve_explore_t n=*s;
    n.last=now;
    unsigned flags=0;
    if (n.last_tap>=0 && now-n.last_tap>=TAP_WINDOW_MS) {
        if (in->awake) {
            if (n.taps[n.last_side>0]>=3) {
                n.automatic=n.automatic?0:n.last_side;
                flags|=MEDVE_EXPLORE_AUTO;
            } else {
                n.jump_at=now;
                flags|=MEDVE_EXPLORE_JUMP;
            }
        }
        n.taps[0]=n.taps[1]=0;
        n.last_tap=-1;
    }
    n.direction=0;
    if (!in->awake) {
        n.automatic=0;
        *s=n;
        *events=flags;
        return true;
    }
    const bool held=in->held && !in->blocked && now-in->pressed_at>HOLD_MS;
    n.direction=held ? (in->x>=MEDVE_EXPLORE_WIDTH/2?1:-1) : n.automatic;
    if (!n.direction) n.last_step=now;
    else {
        const int64_t steps=(now-n.last_step)/MOVE_MS;
        if (steps>0) {
            n.last_step=steps<5?n.last_step+steps*MOVE_MS:now;
            const int32_t next=n.offset+8*n.direction*(int32_t)(steps<4?steps:4);
            n.offset=next<0?0:next>MAX_OFFSET?MAX_OFFSET:next;
            if (n.offset==0 && n.automatic<0) { n.automatic=0; if (!held) n.direction=0; }
        }
    }
    for (unsigned i=0;i<n.count;++i) {
        const int32_t dx=n.world[i]-n.offset-COIN_X;
        if (dx<=-10 || dx>=10) continue;
        memmove(n.world+i,n.world+i+1,(n.count-i-1)*sizeof(n.world[0]));
        --n.count;
        if (n.coins<INT32_MAX) ++n.coins;
        flags|=MEDVE_EXPLORE_COIN;
        break;
    }
    if (!n.count) return false; /* Unreachable for worlds from init. */
    if (n.world[n.count-1]-n.offset<600) {
        const unsigned delta=gap(ctx);
        if (delta<50 || delta>110 || n.count==MEDVE_EXPLORE_COIN_CAP) return false;
        n.world[n.count]=n.world[n.count-1]+(int32_t)delta;
        ++n.count;
    }
    unsigned discard=0;
    while (discard<n.count && n.world[discard]<n.offset-200) ++discard;
    if (discard) {
        n.count=(uint8_t)(n.count-discard);
        memmove(n.world,n.world+discard,n.count*sizeof(n.world[0]));
    }
    *s=n;
    *events=flags;
    return true;
}

int medve_explore_feet_delta(const medve_explore_t *s,int64_t now,bool awake)
{
    if (!s || now<0) return 0;
    if (!awake) return (int)sin(now/900.0);
    if (s->jump_at>=0 && now>=s->jump_at && now-s->jump_at<600)
        return -(int)(sin(PI*((now-s->jump_at)/600.0))*40);
    return s->direction?-(int)(fabs(sin(now/90.0))*6):0;
}
