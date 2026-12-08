#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const int16_t *samples;
    size_t frames;
} medve_zoo_clip_t;

/* A single bounded queue item contains a whole step's sounds. */
bool medve_audio_zoo_enqueue(unsigned events);

bool medve_zoo_sfx_valid(unsigned events);
size_t medve_zoo_sfx_clips(unsigned events,medve_zoo_clip_t clips[2]);
