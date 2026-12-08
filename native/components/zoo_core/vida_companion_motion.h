#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MEDVE_VIDA_CUE_JUMP=0, MEDVE_VIDA_CUE_DANCE, MEDVE_VIDA_CUE_SPIN,
    MEDVE_VIDA_CUE_PARTY, MEDVE_VIDA_CUE_TREMBLE, MEDVE_VIDA_CUE_LAUGH,
    MEDVE_VIDA_CUE_COUNT
} medve_vida_cue_t;

typedef struct {
    double dx,dy,sx,sy;
    bool flip;
} medve_vida_cue_pose_t;

unsigned medve_vida_cue_duration(medve_vida_cue_t motion);
bool medve_vida_cue_pose(medve_vida_cue_t motion,int64_t elapsed,
                         medve_vida_cue_pose_t *pose);
