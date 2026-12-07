/* Compile-time art captured from the bundled procedural Zoo. */
#include "zoo_art.h"
#include <limits.h>
#include <string.h>

typedef struct {
    uint32_t offset, packed;
    int16_t x, y;
    uint16_t w, h;
} medve_zoo_art_frame_t;

typedef struct {
    const char *id;
    medve_zoo_art_frame_t poses[MEDVE_ZOO_ART_POSE_COUNT];
} medve_zoo_art_actor_t;

#include "zoo_art_data.inc"

_Static_assert(sizeof zoo_art_actors / sizeof zoo_art_actors[0] == 14,
               "Revalidate the complete bundled roster");
_Static_assert(sizeof zoo_art_rle <= 384u * 1024u, "Zoo art flash budget");

static const medve_zoo_art_actor_t *actor_by_id(const char *id)
{
    if (!id) return NULL;
    for (size_t i = 0; i < sizeof zoo_art_actors / sizeof zoo_art_actors[0]; ++i) {
        if (strcmp(zoo_art_actors[i].id, id) == 0) return &zoo_art_actors[i];
    }
    return NULL;
}

bool medve_zoo_art_has(const char *id)
{
    return actor_by_id(id) != NULL;
}

bool medve_zoo_art_blit(uint16_t *pixels, size_t width, size_t height,
                       const char *id, medve_zoo_art_pose_t pose,
                       int center_x, int feet_y, bool flip_x)
{
    if (!pixels || !width || !height || width > INT_MAX || height > INT_MAX ||
        width > (SIZE_MAX / sizeof *pixels) / height ||
        (unsigned)pose >= MEDVE_ZOO_ART_POSE_COUNT)
        return false;
    const medve_zoo_art_actor_t *actor = actor_by_id(id);
    if (!actor) return false;
    const medve_zoo_art_frame_t *frame = &actor->poses[pose];
    if (!frame->packed || !frame->w || !frame->h ||
        frame->offset >= sizeof zoo_art_rle ||
        frame->packed > sizeof zoo_art_rle - frame->offset)
        return false;
    const uint8_t *input = zoo_art_rle + frame->offset;
    size_t left = frame->packed, pixel = 0;
    const size_t count = (size_t)frame->w * frame->h;
    while (left) {
        const unsigned tag = *input++;
        --left;
        const size_t run = tag & 127u;
        if (!run || run > count - pixel) return false;
        if (tag & 128u) {
            pixel += run;
            continue;
        }
        if (left < 2) return false;
        const uint16_t color = (uint16_t)(input[0] | (uint16_t)input[1] << 8);
        input += 2;
        left -= 2;
        size_t remain = run;
        while (remain) {
            const size_t col = pixel % frame->w;
            const size_t row = pixel / frame->w;
            const size_t room = frame->w - col;
            const size_t n = remain < room ? remain : room;
            const int64_t y = (int64_t)feet_y + frame->y + (int64_t)row;
            const int64_t dx = (int64_t)frame->x + (int64_t)col;
            const int64_t x = (int64_t)center_x + (flip_x ? -dx : dx);
            if (y >= 0 && y < (int64_t)height) {
                int64_t first = flip_x ? x - (int64_t)n + 1 : x;
                int64_t last = first + (int64_t)n;
                if (first < 0) first = 0;
                if (last > (int64_t)width) last = (int64_t)width;
                if (first < last) {
                    uint16_t *p = pixels + (size_t)y * width + (size_t)first;
                    for (int64_t i = first; i < last; ++i) *p++ = color;
                }
            }
            remain -= n;
            pixel += n;
        }
    }
    return pixel == count;
}

bool medve_zoo_art_hit(const char *id, medve_zoo_art_pose_t pose,
                      int center_x, int feet_y, bool flip_x, int x, int y)
{
    if ((unsigned)pose>=MEDVE_ZOO_ART_POSE_COUNT) return false;
    const medve_zoo_art_actor_t *actor=actor_by_id(id);
    if (!actor) return false;
    const medve_zoo_art_frame_t *frame=&actor->poses[pose];
    const int64_t dx=flip_x?(int64_t)center_x-x:(int64_t)x-center_x;
    const int64_t col=dx-frame->x, row=(int64_t)y-feet_y-frame->y;
    if (col<0 || row<0 || col>=frame->w || row>=frame->h ||
        frame->offset>=sizeof zoo_art_rle ||
        frame->packed>sizeof zoo_art_rle-frame->offset) return false;
    size_t pixel=(size_t)row*frame->w+(size_t)col;
    const uint8_t *input=zoo_art_rle+frame->offset;
    size_t left=frame->packed;
    while (left) {
        const unsigned tag=*input++;
        --left;
        const size_t run=tag&127u;
        const bool transparent=(tag&128u)!=0;
        if (!run || (!transparent && left<2)) return false;
        if (pixel<run) return !transparent;
        pixel-=run;
        if (!transparent) { input+=2; left-=2; }
    }
    return false;
}
