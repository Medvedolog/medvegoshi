#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef enum {
    MEDVE_VIDA_CUE_JUMP=0, MEDVE_VIDA_CUE_DANCE, MEDVE_VIDA_CUE_SPIN,
    MEDVE_VIDA_CUE_PARTY, MEDVE_VIDA_CUE_TREMBLE, MEDVE_VIDA_CUE_LAUGH,
    MEDVE_VIDA_CUE_LOOK, MEDVE_VIDA_CUE_STARTLE,
    MEDVE_VIDA_CUE_APPROACH, MEDVE_VIDA_CUE_HIDE, MEDVE_VIDA_CUE_COUNT
} medve_vida_cue_t;

typedef struct {
    double dx,dy,sx,sy,hide;
    bool flip,hole,dirt;
} medve_vida_cue_pose_t;

unsigned medve_vida_cue_duration(medve_vida_cue_t motion);
bool medve_vida_cue_pose(medve_vida_cue_t motion,int64_t elapsed,
                         medve_vida_cue_pose_t *pose);

enum { MEDVE_VIDA_SPARKLE_START_MS=1261, MEDVE_VIDA_CONFETTI_END_MS=2470, MEDVE_VIDA_COLD_END_MS=2760,
       MEDVE_VIDA_STARTLE_FACE_END_MS=1530, MEDVE_VIDA_APPROACH_BREATH_BEGIN_MS=1601,
       MEDVE_VIDA_APPROACH_BREATH_END_MS=2496 };
/* Draw the source party confetti, in host-endian RGB565. Clipped in place. */
bool medve_vida_party_confetti(uint16_t *pixels,size_t w,size_t h,int cx,int top,int64_t elapsed);
bool medve_vida_spin_sparkles(uint16_t *pixels,size_t w,size_t h,int cx,int top,
                             double half,int64_t clock_ms,int64_t elapsed);
/* Two source music notes with the original 7-row rounded note heads. */
bool medve_vida_dance_notes(uint16_t *pixels,size_t w,size_t h,int cx,int top,
                           double half,int64_t elapsed);
/* Original cold marks and bounded puff in the existing RGB565 surface. */
bool medve_vida_tremble_frost(uint16_t *pixels,size_t w,size_t h,int cx,double head,
                              double half,int64_t clock_ms,int64_t elapsed);
/* Checkerboard breath from the source approach animation. */
bool medve_vida_approach_breath(uint16_t *pixels,size_t w,size_t h,int cx,double head,int64_t elapsed);

/* Source hole palette and timed particles on the common Zoo canvas. */
bool medve_vida_hide_hole(uint16_t *pixels,size_t w,size_t h,int cx,int base);
bool medve_vida_hide_dirt(uint16_t *pixels,size_t w,size_t h,int cx,int base,int64_t elapsed);
