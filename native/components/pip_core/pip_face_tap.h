#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

/* Standalone Pip-KeyPet's short release gate, not its stroke/hold poses.
 * Measure the path after mapping our face to the original 466-square surface. */
typedef struct {
    bool active;
    int x,y;
    int64_t started_us;
    double travel;
} medve_pip_face_tap_t;

static inline void medve_pip_face_tap_cancel(medve_pip_face_tap_t *g) { g->active=false; }

static inline void medve_pip_face_tap_begin(medve_pip_face_tap_t *g,int64_t now_us,int x,int y)
{
    *g=(medve_pip_face_tap_t){.active=now_us>=0,.x=x,.y=y,.started_us=now_us};
}

static inline void medve_pip_face_tap_move(medve_pip_face_tap_t *g,int x,int y,int w,int h)
{
    if (!g->active) return;
    if (w<=0 || h<=0) { medve_pip_face_tap_cancel(g); return; }
    const double dx=((double)x-g->x)*466/w, dy=((double)y-g->y)*466/h;
    g->travel+=hypot(dx,dy);
    g->x=x;
    g->y=y;
    if (g->travel>=25) medve_pip_face_tap_cancel(g);
}

static inline bool medve_pip_face_tap_release(medve_pip_face_tap_t *g,int64_t now_us)
{
    const bool tap=g->active && now_us>=g->started_us && now_us-g->started_us<300000;
    medve_pip_face_tap_cancel(g);
    return tap;
}
