/* Pip-KeyPet original mood table, MIT license, upstream ui/pip.c
 * revision b505d9393bd9b8c0b076c0ef7a4d46921db69071.
 * Kept intact, including all 46 emotional profiles; the rendering adapter
 * below scales geometry for the 220x176 ES3C28P Pip canvas.
 * This is a partial UI port, not the complete upstream animation state machine.
 */
#include "pip_mood_native.h"
#include <stddef.h>
#include <stdint.h>

typedef struct { float w, h, roll, taper, lid, tilt, smile, pw, ph, square, heart, glint, spiral, veins, wet; } shape_t;
#define SHAPE_N (int)(sizeof(shape_t) / sizeof(float))

/* One mood = eye shape + how Pip behaves in it. Anything left out is "neutral":
   w/h/pw/ph of 0 mean the neutral size, look_rate/look_amp/blink of 0 mean 1.
   roll/tilt are for the left eye (+ = inner corner down), mirrored for the right one. */
typedef struct {
    const char *name;
    shape_t s;
    float closed;              /* 0 open .. 1 shut */
    float gx, gy;              /* where it tends to look, -1..1 */
    float head_roll;
    float lid_asym, size_asym; /* right eye: extra lid, extra size */
    float cross;               /* pupils turned inward (+) */
    uint32_t tint;             /* white of the eye, 0 = white */
    float blush;
    float look_rate, look_amp; /* glances: how often, how far */
    float slow;                /* 0..1 sluggish */
    float tremble;             /* px */
    float sway_x, sway_y;      /* slow head circles / nods, rad */
    float nod, wag;            /* answers: the head nods yes / shakes no, rad */
    float blink;               /* blink frequency multiplier */
    float wink;                /* seconds between winks of the right eye, 0 = never */
    uint8_t fx;                /* scene effect around the face */
    const char *text;          /* drawn above the eyes */
    uint32_t text_color;
} mood_def_t;

enum { FX_NONE, FX_SWEAR, FX_RAIN };

#define S(...) .s = {__VA_ARGS__}
static const mood_def_t moods[PIP_MOOD_COUNT] = {
    [PIP_NEUTRAL]     = {.name = "neutral"},
    [PIP_HAPPY]       = {"happy", S(.w = 118, .h = 124, .roll = -.06f, .taper = -.1f, .smile = .42f, .pw = .36f, .ph = .38f), .gy = -.8f, .head_roll = .12f},
    [PIP_SAD]         = {"sad", S(.w = 112, .h = 126, .roll = -.14f, .taper = .15f, .lid = .22f, .tilt = -.35f, .pw = .52f, .ph = .56f), .gy = .55f, .head_roll = -.1f, .slow = .3f},
    [PIP_ANGRY]       = {"angry", S(.w = 114, .h = 114, .roll = .16f, .taper = .3f, .lid = .3f, .tilt = .45f, .pw = .2f, .ph = .4f), .gy = .1f},
    [PIP_SURPRISED]   = {"surprised", S(.w = 124, .h = 160, .taper = -.05f, .pw = .24f, .ph = .26f), .gy = -.1f, .look_rate = 2},
    [PIP_SLEEPY]      = {"sleepy", S(.w = 122, .h = 124, .lid = .5f, .tilt = -.05f, .pw = .44f, .ph = .44f), .gy = .45f, .head_roll = .08f, .slow = .5f, .blink = 1.6f},
    [PIP_ASLEEP]      = {"asleep", S(.w = 122, .h = 124, .pw = .44f, .ph = .44f), .closed = 1, .gy = .4f, .head_roll = .1f},
    [PIP_SKEPTICAL]   = {"skeptical", S(.w = 128, .h = 76, .roll = .04f, .lid = .08f, .pw = .52f, .ph = .3f), .lid_asym = .28f, .head_roll = -.06f},
    [PIP_CURIOUS]     = {"curious", S(.w = 124, .h = 148, .taper = -.05f, .pw = .5f, .ph = .54f), .lid_asym = -.1f, .gy = -.1f, .head_roll = .22f},
    [PIP_LOVE]        = {"love", S(.w = 120, .h = 128, .taper = -.08f, .smile = .2f, .pw = .46f, .ph = .46f, .heart = 1), .gy = -.15f, .head_roll = .1f, .blush = .6f},
    [PIP_DIZZY]       = {"dizzy", S(.w = 120, .h = 128, .lid = .12f, .pw = .34f, .ph = .34f), .lid_asym = .1f},
    [PIP_OUCH]        = {"ouch", S(.w = 126, .h = 26, .roll = .3f, .pw = .2f, .ph = .2f)},

    [PIP_STONED]      = {"stoned", S(.w = 124, .h = 122, .roll = -.04f, .lid = .42f, .tilt = -.04f, .smile = .24f, .pw = .46f, .ph = .48f, .veins = 1),
                         .gy = .1f, .head_roll = .1f, .tint = 0xFFE4E0, .look_amp = .5f, .slow = .75f, .sway_x = .06f, .sway_y = .04f, .blink = .6f},
    [PIP_PINKEYE]     = {"pinkeye", S(.w = 118, .h = 128, .lid = .25f, .tilt = -.1f), .gy = .2f, .lid_asym = .4f, .size_asym = .08f, .tint = 0xFF8C88, .slow = .2f, .blink = 2.5f},
    [PIP_NAUSEOUS]    = {"nauseous", S(.w = 116, .h = 124, .roll = -.06f, .lid = .3f, .tilt = -.2f, .pw = .38f, .ph = .4f), .gy = .2f, .lid_asym = .12f,
                         .tint = 0xD2F2B4, .slow = .4f, .sway_x = .12f, .sway_y = .08f},
    [PIP_SICK]        = {"sick", S(.w = 112, .h = 118, .lid = .38f, .tilt = -.15f, .pw = .36f, .ph = .38f), .gy = .35f, .tint = 0xC6D0DA, .slow = .5f, .tremble = 1, .blink = 1.5f},
    [PIP_TIRED]       = {"tired", S(.w = 120, .h = 120, .lid = .45f, .tilt = -.12f, .pw = .42f, .ph = .44f), .gy = .3f, .look_amp = .6f, .slow = .45f, .blink = 1.8f},
    [PIP_EXHAUSTED]   = {"exhausted", S(.w = 118, .h = 112, .roll = -.06f, .lid = .62f, .tilt = -.15f), .gy = .45f, .head_roll = .12f, .slow = .7f, .sway_y = .05f, .blink = 2},

    [PIP_ANNOYED]     = {"annoyed", S(.w = 116, .h = 124, .roll = .06f, .lid = .2f, .tilt = .22f, .pw = .36f, .ph = .4f), .gx = .5f, .look_rate = .5f, .look_amp = .3f},
    [PIP_FURIOUS]     = {"furious", S(.w = 112, .h = 110, .roll = .2f, .taper = .35f, .lid = .36f, .tilt = .6f, .pw = .16f, .ph = .34f), .tint = 0xFFD6CC, .look_amp = .3f, .tremble = 1.2f},
    [PIP_RAGE]        = {"rage", S(.w = 110, .h = 106, .roll = .24f, .taper = .4f, .lid = .38f, .tilt = .7f, .pw = .14f, .ph = .3f), .tint = 0xFF3A28,
                         .look_rate = .3f, .look_amp = .2f, .tremble = 3},
    [PIP_SWEARING]    = {"swearing", S(.w = 118, .h = 118, .roll = .16f, .taper = .28f, .lid = .3f, .tilt = .5f, .pw = .2f, .ph = .38f), .look_rate = .5f,
                         .tremble = 1.5f, .fx = FX_SWEAR},
    [PIP_INDIGNANT]   = {"indignant", S(.w = 122, .h = 146, .roll = .08f, .lid = .12f, .tilt = .35f, .pw = .26f, .ph = .3f), .gy = -.2f, .head_roll = -.08f, .look_rate = 1.5f},
    [PIP_BELLIGERENT] = {"belligerent", S(.w = 116, .h = 112, .roll = .18f, .taper = .25f, .lid = .34f, .tilt = .5f, .pw = .3f, .ph = .42f), .gy = -.5f,
                         .look_rate = .4f, .look_amp = .2f},
    [PIP_HURT]        = {"hurt", S(.w = 114, .h = 124, .roll = -.12f, .lid = .2f, .tilt = -.32f, .pw = .5f, .ph = .54f, .glint = 1, .wet = 1),
                         .gx = -.3f, .gy = .3f, .head_roll = -.12f, .look_amp = .3f, .slow = .3f, .tremble = .4f},

    [PIP_DISGUSTED]   = {"disgusted", S(.w = 118, .h = 104, .roll = -.1f, .lid = .3f, .tilt = -.1f, .smile = .25f, .pw = .32f, .ph = .34f), .gx = -.8f, .gy = .35f,
                         .head_roll = -.15f, .lid_asym = .2f, .tint = 0xE8F4D4},
    [PIP_SUSPICIOUS]  = {"suspicious", S(.w = 124, .h = 86, .lid = .44f, .tilt = .08f, .pw = .32f, .ph = .3f), .head_roll = .08f, .lid_asym = .08f,
                         .look_rate = .25f, .look_amp = .12f, .slow = .3f}, /* stares right at you */
    [PIP_CYNICAL]     = {"cynical", S(.w = 120, .h = 108, .lid = .42f, .tilt = -.08f, .pw = .34f, .ph = .36f), .gx = .3f, .gy = -.85f, .head_roll = .1f, .lid_asym = .1f,
                         .look_rate = .3f},
    [PIP_AFRAID]      = {"afraid", S(.w = 126, .h = 160, .roll = -.1f, .taper = -.1f, .lid = .08f, .tilt = -.3f, .pw = .18f, .ph = .2f), .gy = .1f,
                         .look_rate = 2.5f, .look_amp = .5f, .tremble = 2.2f},
    [PIP_NERVOUS]     = {"nervous", S(.w = 118, .h = 140, .lid = .06f, .tilt = -.15f, .pw = .3f, .ph = .32f), .look_rate = 4, .look_amp = .7f, .tremble = .8f, .blink = 2.2f},
    [PIP_DESPONDENT]  = {"despondent", S(.w = 108, .h = 114, .roll = -.12f, .lid = .34f, .tilt = -.4f, .pw = .42f, .ph = .46f), .gy = .7f, .head_roll = -.1f,
                         .look_rate = .4f, .look_amp = .4f, .slow = .6f},
    [PIP_LONELY]      = {"lonely", S(.w = 100, .h = 112, .roll = -.08f, .lid = .18f, .tilt = -.25f, .pw = .46f, .ph = .5f), .gx = -.6f, .gy = .5f, .tint = 0xD4DCE8,
                         .look_rate = .4f, .slow = .5f},
    [PIP_GLOOMY]      = {"gloomy", S(.w = 118, .h = 104, .lid = .5f, .tilt = .02f, .pw = .36f, .ph = .38f), .gy = .45f, .tint = 0x9EA3AA, .look_rate = .3f, .slow = .5f,
                         .fx = FX_RAIN},
    [PIP_DULL]        = {"dull", S(.w = 122, .h = 126, .lid = .35f, .pw = .3f, .ph = .32f), .head_roll = .15f, .lid_asym = .1f, .cross = .7f, .look_rate = .3f,
                         .slow = .6f, .blink = .5f},
    [PIP_SHY]         = {"shy", S(.w = 112, .h = 124, .roll = -.06f, .lid = .12f, .tilt = -.15f, .smile = .15f, .pw = .44f, .ph = .46f), .gx = -.7f, .gy = .55f,
                         .head_roll = -.15f, .blush = .9f, .look_rate = .6f, .look_amp = .4f},
    [PIP_SMUG]        = {"smug", S(.w = 124, .h = 104, .lid = .38f, .tilt = -.06f, .smile = .3f, .pw = .36f, .ph = .38f), .gx = .35f, .gy = -.1f, .head_roll = .14f,
                         .lid_asym = .08f, .look_rate = .4f, .slow = .2f},
    [PIP_BORED]       = {"bored", S(.w = 122, .h = 114, .lid = .45f, .tilt = -.04f, .pw = .34f, .ph = .36f), .gx = .5f, .gy = -.5f, .look_rate = .3f, .slow = .5f, .blink = .7f},
    [PIP_SHOCKED]     = {"shocked", S(.w = 138, .h = 172, .taper = -.08f, .pw = .14f, .ph = .15f), .look_rate = .02f, .look_amp = .05f, .tremble = 1, .blink = .05f,
                         .text = "!", .text_color = 0xFFFFFF},
    [PIP_DISMAYED]    = {"dismayed", S(.w = 118, .h = 146, .roll = -.12f, .lid = .12f, .tilt = -.4f, .pw = .3f, .ph = .32f), .gy = .1f, .look_rate = 2.5f,
                         .look_amp = .6f, .tremble = .6f},
    [PIP_PUZZLED]     = {"puzzled", S(.w = 120, .h = 132, .pw = .36f, .ph = .38f), .gx = .3f, .gy = -.3f, .head_roll = -.22f, .lid_asym = .3f, .size_asym = -.15f,
                         .look_rate = .5f, .text = "?", .text_color = 0xFFFFFF},

    [PIP_AMAZED]      = {"amazed", S(.w = 132, .h = 160, .taper = -.06f, .pw = .48f, .ph = .5f, .glint = 1), .gy = -.25f, .look_rate = .5f, .look_amp = .4f},
    /* one brow down, the other eye wide, chin up, looking right at you, and a wink now and then */
    [PIP_CHEEKY]      = {"cheeky", S(.w = 120, .h = 126, .lid = .22f, .tilt = .35f, .smile = .12f, .pw = .36f, .ph = .4f), .gy = -.25f, .head_roll = -.18f,
                         .lid_asym = -.3f, .size_asym = .1f, .look_rate = 1.2f, .look_amp = .3f, .wink = 2.8f},
    [PIP_CONTENT]     = {"content", S(.w = 124, .h = 124, .roll = -.06f, .taper = -.1f, .smile = .72f, .pw = .36f, .ph = .38f), .gy = -.3f, .head_roll = .1f, .look_rate = .3f, .slow = .4f, .blink = .6f},
    [PIP_COMFY]       = {"comfy", S(.w = 124, .h = 118, .lid = .38f, .smile = .2f, .pw = .4f, .ph = .42f), .gy = .1f, .look_rate = .3f, .slow = .6f, .blink = .5f},

    /* looking right at you, the head nods / shakes */
    [PIP_YES]         = {"yes", S(.w = 120, .h = 130, .taper = -.05f, .smile = .25f, .pw = .42f, .ph = .44f, .glint = .4f), .head_roll = .06f,
                         .look_rate = .1f, .look_amp = .1f, .nod = .13f},
    [PIP_NO]          = {"no", S(.w = 118, .h = 120, .roll = .04f, .lid = .2f, .tilt = .2f, .pw = .36f, .ph = .4f), .look_rate = .1f, .look_amp = .1f,
                         .wag = .2f},
};
#undef S

static float limit01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static uint16_t to_rgb565(uint32_t rgb)
{
    return (uint16_t)((((rgb >> 19) & 31u) << 11) |
                      (((rgb >> 10) & 63u) << 5) |
                      ((rgb >> 3) & 31u));
}

const char *medve_pip_mood_name(int mood)
{
    if (mood < 0 || mood >= PIP_MOOD_COUNT) return NULL;
    return moods[mood].name;
}

bool medve_pip_mood_target(face_t *dst, int mood,
                           float look_x, float look_y, float blink)
{
    if (!dst || mood < 0 || mood >= PIP_MOOD_COUNT) return false;
    const mood_def_t *m = &moods[mood];
    shape_t v = m->s;
    if (v.w == 0.0f) v.w = 118.0f;
    if (v.h == 0.0f) v.h = 138.0f;
    if (v.pw == 0.0f) v.pw = 0.40f;
    if (v.ph == 0.0f) v.ph = 0.44f;

    /* RGB565 palette: preserve the original mood tint, with the
       MedveGoshi native eye, cheek and accent colors. */
    dst->color = to_rgb565(m->tint ? m->tint : 0xFFFFFFu);
    dst->pupil_color = 0x18C3u;
    dst->heart_color = 0xFA2Fu;
    dst->blush_color = 0xFBD4u;
    dst->water_color = 0xAEDFu;
    dst->vein_color = 0xD9A7u;
    dst->shading = 0.0f;
    dst->blush = limit01(m->blush);

    for (int i = 0; i < 2; i++) {
        eye_t *e = &dst->eye[i];
        const float side = i ? -1.0f : 1.0f;
        e->x = i ? 158.0f : 62.0f;
        e->y = 87.0f;
        e->w = v.w * 0.5424f * (i ? (1.0f + m->size_asym) : 1.0f);
        e->h = v.h * 0.6667f;
        e->depth = 36.0f;
        e->yaw = i ? 0.12f : -0.12f;
        e->pitch = 0.0f;
        e->roll = side * v.roll + m->head_roll * 0.45f;
        e->taper = v.taper;
        e->lid = limit01(v.lid + m->closed + (i ? m->lid_asym : 0.0f));
        if (blink > e->lid) e->lid = limit01(blink);
        e->tilt = side * v.tilt;
        e->smile = v.smile;
        e->look_x = look_x + m->gx * 0.16f + side * m->cross * 0.10f;
        e->look_y = look_y + m->gy * 0.14f;
        e->pw = v.pw;
        e->ph = v.ph;
        e->square = v.square;
        e->heart = v.heart;
        e->wobble = m->tremble * 0.4f;
        e->glint = v.glint > 0.0f ? v.glint : 0.7f;
        e->spiral = v.spiral;
        e->veins = v.veins;
        e->wet = v.wet;
    }
    return true;
}
