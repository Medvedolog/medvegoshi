#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

/* Pip-KeyPet's 466px touch thresholds mapped to our rectangular face.
 * A confirmed tap, visual gaze, and physical strokes are separate outcomes. */
typedef struct {
    bool active,petting;
    int x,y;
    int64_t started_us,last_frame_us,last_move_us,stroke_us,petting_us;
    double travel;
} medve_pip_face_tap_t;

typedef struct {
    bool recent,stroke,love;
} medve_pip_face_stroke_t;

static inline void medve_pip_face_tap_cancel(medve_pip_face_tap_t *g) { g->active=false; }

static inline void medve_pip_face_tap_begin(medve_pip_face_tap_t *g,int64_t now_us,int x,int y)
{
    *g=(medve_pip_face_tap_t){.active=now_us>=0,.x=x,.y=y,.started_us=now_us,
                            .last_frame_us=now_us,.last_move_us=-1};
}

static inline void medve_pip_face_tap_move(medve_pip_face_tap_t *g,int64_t now_us,
                                         int x,int y,int w,int h)
{
    if (!g->active) return;
    if (w<=0 || h<=0 || now_us<g->last_frame_us ||
        (g->last_move_us>=0 && now_us<g->last_move_us)) {
        medve_pip_face_tap_cancel(g);
        return;
    }
    const double dx=((double)x-g->x)*466/w, dy=((double)y-g->y)*466/h;
    const double step=hypot(dx,dy);
    g->travel+=step;
    g->x=x;
    g->y=y;
    if (step>1.5) g->last_move_us=now_us;
    if (!g->petting && now_us-g->started_us>450000 && g->travel>80) {
        g->petting=true;
        g->last_frame_us=now_us;
    }
}

static inline bool medve_pip_face_tap_release(medve_pip_face_tap_t *g,int64_t now_us)
{
    const bool tap=g->active && now_us>=g->last_frame_us &&
        now_us-g->started_us<300000 && g->travel<25;
    medve_pip_face_tap_cancel(g);
    return tap;
}

static inline bool medve_pip_face_gaze(const medve_pip_face_tap_t *g,int w,int h,float *x,float *y)
{
    if (!g->active || g->petting || w<=0 || h<=0) return false;
    /* The pointer can sit at the edge for one LVGL sample before PRESS_LOST. */
    const double nx=fmin(1.0,fmax(0.0,(double)g->x/w));
    const double ny=fmin(1.0,fmax(0.0,(double)g->y/h));
    *x=(float)((nx*466-233)/160);
    *y=(float)((ny*466-233)/160);
    return true;
}

static inline medve_pip_face_stroke_t medve_pip_face_stroke_frame(medve_pip_face_tap_t *g,
                                                                 int64_t now_us)
{
    medve_pip_face_stroke_t out={0};
    if (!g->active) return out;
    if (now_us<g->last_frame_us) { medve_pip_face_tap_cancel(g);return out; }
    const int64_t dt=now_us-g->last_frame_us;
    g->last_frame_us=now_us;
    if (!g->petting || g->last_move_us<0 || now_us<g->last_move_us ||
        now_us-g->last_move_us>=300000) return out;
    out.recent=true;
    /* Bound a skipped LVGL frame: never grant several strokes after a stall. */
    if (dt<300000) {
        if (g->petting_us<=2500000) g->petting_us+=dt;
        g->stroke_us+=dt;
        if (g->stroke_us>500000) { out.stroke=true;g->stroke_us=0; }
    }
    out.love=g->petting_us>2500000;
    return out;
}
