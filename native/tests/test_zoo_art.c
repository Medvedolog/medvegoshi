/* Verify source-generated art, byte order, transparency, clipping and flip. */
#include "zoo_art.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MEDVE_ZOO_ART_TEST_HASHES 1
#include "zoo_art_data.inc"

enum { W = 240, H = 284, CX = 120, FEET = 205, BG = 0x1234 };
static uint16_t canvas[W * H];
static uint16_t extra[W * H];
static const char *const ids[] = {
    "capi", "elefante", "pato", "polvo", "calopsita", "cachorro", "gato",
    "et", "sapinho", "pip", "girafa", "bjorni", "ryska", "fennec"
};

static void reset(uint16_t *pixels, size_t width, size_t height)
{
    for (size_t i = 0; i < width * height; ++i) pixels[i] = BG;
}

static uint32_t digest(const uint16_t *pixels)
{
    uint32_t hash = UINT32_C(2166136261);
    for (size_t i = 0; i < W * H; ++i)
        hash = (hash ^ pixels[i]) * UINT32_C(16777619);
    return hash;
}

int main(void)
{
    _Static_assert(sizeof ids / sizeof ids[0] ==
                   sizeof zoo_art_golden_hashes / sizeof zoo_art_golden_hashes[0],
                   "All generated actors tested");
    assert(!medve_zoo_art_has(NULL) && !medve_zoo_art_has("naufrago"));
    assert(!medve_zoo_art_blit(NULL, 1, 1, "capi", 0, CX, FEET, false));
    assert(!medve_zoo_art_blit(canvas, 0, 1, "capi", 0, CX, FEET, false));
    assert(!medve_zoo_art_blit(canvas, SIZE_MAX, 9, "capi", 0, CX, FEET, false));
    assert(!medve_zoo_art_blit(canvas, 1, 1, "unknown", 0, CX, FEET, false));
    assert(!medve_zoo_art_blit(canvas, 1, 1, "capi", (medve_zoo_art_pose_t)-1, CX, FEET, false));
    assert(!medve_zoo_art_blit(canvas, 1, 1, "capi", MEDVE_ZOO_ART_POSE_COUNT, CX, FEET, false));
    assert(!medve_zoo_art_portrait(NULL) && !medve_zoo_art_portrait("unknown"));
    const size_t portrait_cells=MEDVE_ZOO_PORTRAIT_SIDE*MEDVE_ZOO_PORTRAIT_SIDE;
    for (size_t i=0;i<sizeof ids/sizeof ids[0];++i) {
        const uint16_t *thumb=medve_zoo_art_portrait(ids[i]);
        assert(thumb && (uintptr_t)thumb%4==0);
        unsigned different=0;
        for (size_t n=0;n<portrait_cells;++n) different+=thumb[n]!=thumb[0];
        assert(different>=30);
        for (size_t j=0;j<i;++j)
            assert(memcmp(thumb,medve_zoo_art_portrait(ids[j]),portrait_cells*sizeof *thumb));
    }
    unsigned checks = 0;
    for (size_t i = 0; i < sizeof ids / sizeof ids[0]; ++i) {
        assert(medve_zoo_art_has(ids[i]));
        for (int pose = 0; pose < MEDVE_ZOO_ART_POSE_COUNT; ++pose) {
            reset(canvas, W, H);
            assert(medve_zoo_art_blit(canvas, W, H, ids[i], pose, CX, FEET, false));
            assert(digest(canvas) == zoo_art_golden_hashes[i][0][pose]);
            assert(canvas[0] == BG && canvas[W*H-1] == BG);
            assert(!medve_zoo_art_hit(ids[i],pose,CX,FEET,false,0,0));
            size_t opaque=0;
            while (opaque<W*H && canvas[opaque]==BG) ++opaque;
            assert(opaque<W*H);
            const int hx=(int)(opaque%W),hy=(int)(opaque/W);
            assert(medve_zoo_art_hit(ids[i],pose,CX,FEET,false,hx,hy));
            assert(medve_zoo_art_hit(ids[i],pose,CX,FEET,true,2*CX-hx,hy));
            assert(!medve_zoo_art_hit(ids[i],pose,INT_MAX,INT_MAX,true,INT_MIN,INT_MIN));
            reset(extra, W, H);
            assert(medve_zoo_art_blit(extra, W, H, ids[i], pose, CX, FEET, true));
            for (int y = 0; y < H; ++y) {
                for (int x = 0; x < W; ++x) {
                    const int mx = 2*CX-x;
                    assert(extra[y*W+x] == (mx>=0 && mx<W ? canvas[y*W+mx] : BG));
                }
            }
            /* A screen clipped to source rectangle [119,144)×[155,166). */
            enum { CW=25, CH=11, X0=119, Y0=155 };
            uint16_t clipped[CW*CH+2];
            reset(clipped, CW*CH+2, 1);
            assert(medve_zoo_art_blit(clipped+1, CW, CH, ids[i], pose,
                                     CX-X0, FEET-Y0, false));
            assert(clipped[0] == BG && clipped[CW*CH+1] == BG);
            for (int y = 0; y < CH; ++y)
                for (int x = 0; x < CW; ++x)
                    assert(clipped[1+y*CW+x] == canvas[(Y0+y)*W+X0+x]);
            uint16_t offscreen = BG;
            assert(medve_zoo_art_blit(&offscreen, 1, 1, ids[i], pose,
                                     INT_MIN, INT_MAX, true));
            assert(offscreen == BG);
            ++checks;
        }
    }
    const medve_zoo_life_stage_t stages[]={MEDVE_ZOO_LIFE_JUVENILE,MEDVE_ZOO_LIFE_ELDER};
    for (size_t i=0;i<sizeof ids/sizeof ids[0];++i)
        for (unsigned s=0;s<2;++s) for (int p=0;p<MEDVE_ZOO_ART_POSE_COUNT;++p) {
            reset(canvas,W,H);
            assert(medve_zoo_art_blit_stage(canvas,W,H,ids[i],stages[s],p,false,CX,FEET,false));
            assert(digest(canvas)==zoo_art_golden_hashes[i][s+1][p]);
            size_t opaque=0;
            while (opaque<W*H && canvas[opaque]==BG) ++opaque;
            assert(opaque<W*H && medve_zoo_art_hit_stage(ids[i],stages[s],p,CX,FEET,false,
                                                         opaque%W,opaque/W));
            ++checks;
        }
    for (unsigned i=0;i<3;++i) {
        reset(canvas,W,H);
        assert(medve_zoo_art_blit_stage(canvas,W,H,"capi",
            i==2?MEDVE_ZOO_LIFE_STAR:MEDVE_ZOO_LIFE_EGG,MEDVE_ZOO_ART_IDLE,i==1,CX,FEET,false));
        assert(digest(canvas)==zoo_art_special_hashes[i]);
        ++checks;
    }
    const unsigned scales[][2]={{140,1000},{580,1280},{1080,880},{1800,1800}};
    for (unsigned i=0;i<sizeof scales/sizeof scales[0];++i) for (unsigned f=0;f<2;++f) {
        reset(canvas,W,H);
        const int cx=i==3?15:CX,feet=i==3?60:FEET;
        const unsigned sx=scales[i][0],sy=scales[i][1];
        assert(medve_zoo_art_blit_scaled(canvas,W,H,"cachorro",MEDVE_ZOO_LIFE_ADULT,
            MEDVE_ZOO_ART_HAPPY,false,cx,feet,f,sx,sy));
        unsigned drawn=0;
        for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
            const bool hit=medve_zoo_art_hit_scaled("cachorro",MEDVE_ZOO_LIFE_ADULT,
                MEDVE_ZOO_ART_HAPPY,cx,feet,f,x,y,sx,sy);
            assert(hit==(canvas[y*W+x]!=BG));
            drawn+=hit;
        }
        assert(drawn>10);
    }
    assert(!medve_zoo_art_blit_scaled(canvas,W,H,"cachorro",MEDVE_ZOO_LIFE_ADULT,
        MEDVE_ZOO_ART_HAPPY,false,CX,FEET,false,0,1000));
    printf("Zoo source art: %u source frames verified; mirror/clip checked on adult poses\n", checks);
    return 0;
}
