/* Release-based Zoo Companion teaching input from original main.py.
 * Coordinates are normalized to the original 240-wide scene. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { MEDVE_ZOO_TEACH_HOLD_MS=900, MEDVE_ZOO_TEACH_MOVE_PX=5 };
typedef enum {
    MEDVE_ZOO_TEACH_NONE, MEDVE_ZOO_TEACH_AFFECTION, MEDVE_ZOO_TEACH_TOUCH,
    MEDVE_ZOO_TEACH_PRAISE, MEDVE_ZOO_TEACH_QUIET,
} medve_zoo_teach_t;
typedef struct {
    int16_t x,y;
    int64_t at;
    bool down, body, moved;
} medve_zoo_teach_contact_t;

static inline bool medve_zoo_teach_press(medve_zoo_teach_contact_t *s,
                                         int16_t x,int16_t y,int64_t now,bool body)
{
    if (!s || s->down || now<0) return false;
    *s=(medve_zoo_teach_contact_t){.x=x,.y=y,.at=now,.down=true,.body=body};
    return true;
}
static inline void medve_zoo_teach_move(medve_zoo_teach_contact_t *s,int16_t x,int16_t y)
{
    if (!s || !s->down || s->moved) return;
    const int dx=(int)x-s->x,dy=(int)y-s->y;
    s->moved=(dx<0?-dx:dx)+(dy<0?-dy:dy)>MEDVE_ZOO_TEACH_MOVE_PX;
}
static inline void medve_zoo_teach_cancel(medve_zoo_teach_contact_t *s)
{ if (s) s->down=false; }
static inline medve_zoo_teach_t medve_zoo_teach_release(medve_zoo_teach_contact_t *s,
                                                        int16_t x,int16_t y,int64_t now)
{
    if (!s || !s->down) return MEDVE_ZOO_TEACH_NONE;
    medve_zoo_teach_move(s,x,y);
    s->down=false;
    if (s->moved || now<s->at) return MEDVE_ZOO_TEACH_NONE;
    if (now-s->at>=MEDVE_ZOO_TEACH_HOLD_MS)
        return s->body?MEDVE_ZOO_TEACH_PRAISE:MEDVE_ZOO_TEACH_QUIET;
    return s->body?MEDVE_ZOO_TEACH_AFFECTION:MEDVE_ZOO_TEACH_TOUCH;
}
