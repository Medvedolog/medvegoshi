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
    medve_zoo_art_frame_t poses[3][MEDVE_ZOO_ART_POSE_COUNT];
} medve_zoo_art_actor_t;

#include "zoo_art_data.inc"

_Static_assert(sizeof zoo_art_actors / sizeof zoo_art_actors[0] == 14,
               "Revalidate the complete bundled roster");
_Static_assert(sizeof zoo_art_rle <= 896u * 1024u, "Zoo art flash budget");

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

static const medve_zoo_art_frame_t *frame_for(const char *id,
    medve_zoo_life_stage_t stage, medve_zoo_art_pose_t pose, bool cracked)
{
    const medve_zoo_art_actor_t *actor = actor_by_id(id);
    if (!actor || (unsigned)pose >= MEDVE_ZOO_ART_POSE_COUNT) return NULL;
    switch(stage) {
    case MEDVE_ZOO_LIFE_EGG: return &zoo_art_special[cracked ? 1 : 0];
    case MEDVE_ZOO_LIFE_JUVENILE: return &actor->poses[1][pose];
    case MEDVE_ZOO_LIFE_ADULT: return &actor->poses[0][pose];
    case MEDVE_ZOO_LIFE_ELDER: return &actor->poses[2][pose];
    case MEDVE_ZOO_LIFE_STAR: return &zoo_art_special[2];
    default: return NULL;
    }
}

_Static_assert(sizeof zoo_picker_portraits / sizeof zoo_picker_portraits[0] ==
               sizeof zoo_art_actors / sizeof zoo_art_actors[0], "portrait roster");
_Static_assert(sizeof zoo_picker_portraits <= 22u * 1024u, "portrait flash budget");

const uint16_t *medve_zoo_art_portrait(const char *id)
{
    const medve_zoo_art_actor_t *actor = actor_by_id(id);
    return actor ? zoo_picker_portraits[actor-zoo_art_actors] : NULL;
}

static bool scale_ok(unsigned sx,unsigned sy)
{
    return sx>=100 && sx<=1800 && sy>=100 && sy<=1800;
}
static int64_t floor_div(int64_t x,unsigned d)
{
    return x>=0?x/d:-((-x+d-1)/d);
}
static int64_t scale_at(int64_t v,unsigned scale)
{
    return scale==1000?v:floor_div(v*scale,1000);
}
static int64_t unscale_at(int64_t p,unsigned scale)
{
    /* Last source cell whose floor-scaled start is at most p. */
    return scale==1000?p:-floor_div(-(p+1)*1000,scale)-1;
}
bool medve_zoo_art_effect_anchor(const char *id,medve_zoo_life_stage_t stage,
                              medve_zoo_art_pose_t pose,unsigned sx,unsigned sy,
                              int *top,double *half)
{
    const medve_zoo_art_frame_t *frame=frame_for(id,stage,pose,false);
    if (!frame || !top || !half || !scale_ok(sx,sy)) return false;
    *top=(int)scale_at(frame->y,sy);
    *half=(double)frame->w*sx/2000.0;
    return true;
}

bool medve_zoo_art_blit_scaled(uint16_t *pixels, size_t width, size_t height,
                       const char *id, medve_zoo_life_stage_t stage,
                       medve_zoo_art_pose_t pose, bool cracked,
                       int center_x, int feet_y, bool flip_x,unsigned sx,unsigned sy)
{
    if (!scale_ok(sx,sy) || !pixels || !width || !height || width > INT_MAX || height > INT_MAX ||
        width > (SIZE_MAX / sizeof *pixels) / height) return false;
    const medve_zoo_art_frame_t *frame = frame_for(id,stage,pose,cracked);
    if (!frame) return false;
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
            const int64_t dy=frame->y+(int64_t)row;
            const int64_t dx=frame->x+(int64_t)col;
            int64_t y=(int64_t)feet_y+scale_at(dy,sy);
            int64_t y_end=(int64_t)feet_y+scale_at(dy+1,sy);
            const int64_t left_at=scale_at(dx,sx),right_at=scale_at(dx+(int64_t)n,sx);
            int64_t first=(int64_t)center_x+(flip_x?1-right_at:left_at);
            int64_t last=(int64_t)center_x+(flip_x?1-left_at:right_at);
            if (first<0) first=0;
            if (last>(int64_t)width) last=(int64_t)width;
            if (y<0) y=0;
            if (y_end>(int64_t)height) y_end=(int64_t)height;
            if (first<last)
                for (;y<y_end;++y) {
                    uint16_t *p=pixels+(size_t)y*width+(size_t)first;
                    for (int64_t i=first;i<last;++i) *p++=color;
                }
            remain -= n;
            pixel += n;
        }
    }
    return pixel == count;
}

bool medve_zoo_art_blit_stage(uint16_t *pixels,size_t width,size_t height,const char *id,
                         medve_zoo_life_stage_t stage,medve_zoo_art_pose_t pose,bool cracked,
                         int center_x,int feet_y,bool flip_x)
{
    return medve_zoo_art_blit_scaled(pixels,width,height,id,stage,pose,cracked,
                                     center_x,feet_y,flip_x,1000,1000);
}

bool medve_zoo_art_hit_scaled(const char *id, medve_zoo_life_stage_t stage,
                      medve_zoo_art_pose_t pose, int center_x, int feet_y,
                      bool flip_x, int x, int y,unsigned sx,unsigned sy)
{
    if (!scale_ok(sx,sy) || stage==MEDVE_ZOO_LIFE_STAR) return false;
    const medve_zoo_art_frame_t *frame=frame_for(id,stage,pose,false);
    if (!frame) return false;
    const int64_t dx=flip_x?(int64_t)center_x-x:(int64_t)x-center_x;
    const int64_t col=unscale_at(dx,sx)-frame->x, row=unscale_at((int64_t)y-feet_y,sy)-frame->y;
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


bool medve_zoo_art_hit_stage(const char *id,medve_zoo_life_stage_t stage,
                          medve_zoo_art_pose_t pose,int cx,int feet,bool flip,int x,int y)
{
    return medve_zoo_art_hit_scaled(id,stage,pose,cx,feet,flip,x,y,1000,1000);
}

bool medve_zoo_art_blit(uint16_t *pixels, size_t width, size_t height,
                       const char *id, medve_zoo_art_pose_t pose,
                       int center_x, int feet_y, bool flip_x)
{
    return medve_zoo_art_blit_stage(pixels,width,height,id,MEDVE_ZOO_LIFE_ADULT,
                                   pose,false,center_x,feet_y,flip_x);
}

bool medve_zoo_art_hit(const char *id, medve_zoo_art_pose_t pose,
                      int center_x, int feet_y, bool flip_x, int x, int y)
{
    return medve_zoo_art_hit_stage(id,MEDVE_ZOO_LIFE_ADULT,pose,center_x,
                                  feet_y,flip_x,x,y);
}
