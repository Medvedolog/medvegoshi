#ifndef MEDVE_ZOO_ART_H
#define MEDVE_ZOO_ART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "zoo_lifecycle.h"

typedef enum {
    MEDVE_ZOO_ART_IDLE = 0,
    MEDVE_ZOO_ART_BLINK,
    MEDVE_ZOO_ART_HAPPY,
    MEDVE_ZOO_ART_SAD,
    MEDVE_ZOO_ART_ASLEEP,
    MEDVE_ZOO_ART_EAT,
    MEDVE_ZOO_ART_SURPRISED,
    MEDVE_ZOO_ART_SICK,
    MEDVE_ZOO_ART_POSE_COUNT
} medve_zoo_art_pose_t;

bool medve_zoo_art_has(const char *id);
enum { MEDVE_ZOO_PORTRAIT_SIDE = 28 };
/* Static RGB565 tile in flash; NULL for an unknown stable Zoo ID. */
const uint16_t *medve_zoo_art_portrait(const char *id);
/* Paint host-endian RGB565 onto caller-owned width*height pixels, preserving
   the background, including when black is an opaque source pixel. Positive Y
   points down, and mirroring is about center_x. Off-canvas pixels are clipped.
   This is static source artwork, not a lifecycle or animation clock. */
bool medve_zoo_art_blit(uint16_t *pixels, size_t width, size_t height,
                       const char *id, medve_zoo_art_pose_t pose,
                       int center_x, int feet_y, bool flip_x);

/* Hit-test in the same coordinates as blit, including mirrored art. */
bool medve_zoo_art_hit(const char *id, medve_zoo_art_pose_t pose,
                      int center_x, int feet_y, bool flip_x, int x, int y);

bool medve_zoo_art_blit_stage(uint16_t *pixels, size_t width, size_t height,
                        const char *id, medve_zoo_life_stage_t stage,
                        medve_zoo_art_pose_t pose, bool cracked,
                        int center_x, int feet_y, bool flip_x);
bool medve_zoo_art_hit_stage(const char *id, medve_zoo_life_stage_t stage,
                        medve_zoo_art_pose_t pose, int center_x, int feet_y,
                        bool flip_x, int x, int y);
/* Tight scaled rectangle: top relative to feet and horizontal half-width. */
bool medve_zoo_art_effect_anchor(const char *id,medve_zoo_life_stage_t stage,
                              medve_zoo_art_pose_t pose,unsigned sx,unsigned sy,
                              int *top,double *half);
/* RLE runs scale about the feet with no scratch image; 1000 = identity. */
bool medve_zoo_art_blit_scaled(uint16_t *pixels,size_t width,size_t height,
                         const char *id,medve_zoo_life_stage_t stage,
                         medve_zoo_art_pose_t pose,bool cracked,int center_x,int feet_y,
                         bool flip_x,unsigned sx,unsigned sy);
bool medve_zoo_art_hit_scaled(const char *id,medve_zoo_life_stage_t stage,
                         medve_zoo_art_pose_t pose,int center_x,int feet_y,bool flip_x,
                         int x,int y,unsigned sx,unsigned sy);
#endif
