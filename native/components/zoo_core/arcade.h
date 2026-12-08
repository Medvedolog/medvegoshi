/* Original ports/es3c28p_games.py rules, no pet progress or persistence. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { MEDVE_ARCADE_STARS, MEDVE_ARCADE_PAWS } medve_arcade_game_t;
typedef uint8_t (*medve_arcade_random_t)(void *ctx);
typedef struct {
    medve_arcade_game_t game;
    int x,y;
    uint32_t points,missed;
    int64_t frame_at,target_at,last;
    bool running,down;
} medve_arcade_t;

static inline bool medve_arcade_start(medve_arcade_t *s,medve_arcade_game_t game,int64_t now,
                                      medve_arcade_random_t random,void *ctx)
{
    if(!s || now<0 || !random || (game!=MEDVE_ARCADE_STARS && game!=MEDVE_ARCADE_PAWS))return false;
    *s=(medve_arcade_t){.game=game,.x=24+random(ctx)%184,.y=45,
                       .frame_at=now,.target_at=now,.last=now,.running=true};
    return true;
}
static inline void medve_arcade_stop(medve_arcade_t *s)
{ if(s){s->running=false;s->down=false;} }

/* Source updated once, not `delta/80` times, after a stalled refresh. */
static inline bool medve_arcade_frame(medve_arcade_t *s,int64_t now,
                                     medve_arcade_random_t random,void *ctx)
{
    if(!s || !s->running || now<s->last || !random)return false;
    s->last=now;
    if(now-s->frame_at<80)return false;
    s->frame_at=now;
    if(s->game==MEDVE_ARCADE_STARS) {
        s->y+=3;
        if(s->y>=250) {
            s->y=50;s->x=24+random(ctx)%184;
            if(s->missed<UINT32_MAX)++s->missed;
        }
    } else if(now-s->target_at>3500) {
        s->target_at=now;
        s->x=24+random(ctx)%184;
        s->y=65+random(ctx)%155;
    }
    return true;
}
static inline bool medve_arcade_contact(medve_arcade_t *s,int64_t now,bool down,
                                       int16_t x,int16_t y,medve_arcade_random_t random,void *ctx)
{
    if(!s || !s->running || now<s->last || !random)return false;
    s->last=now;
    if(!down){s->down=false;return false;}
    if(s->down)return false;
    s->down=true;
    const int dx=x-s->x,dy=y-s->y;
    if(dx< -20 || dx>20 || dy< -20 || dy>20)return false;
    if(s->points<UINT32_MAX)++s->points;
    s->y=50;s->x=24+random(ctx)%184;s->target_at=now;
    return true;
}
