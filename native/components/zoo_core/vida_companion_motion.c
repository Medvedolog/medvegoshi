/* Sprite geometry from the six corresponding vida.py::MOVES functions. */
#include "vida_companion_motion.h"
#include <math.h>
#include <limits.h>

#define PI 3.14159265358979323846
static double seg(double u,double a,double b)
{
    double s=(u-a)/(b-a);
    return s<0?0:s>1?1:s;
}
unsigned medve_vida_cue_duration(medve_vida_cue_t motion)
{
    static const unsigned d[]={2460,4200,1800,2600,3000,2600};
    return (unsigned)motion<MEDVE_VIDA_CUE_COUNT?d[motion]:0;
}
bool medve_vida_cue_pose(medve_vida_cue_t motion,int64_t elapsed,
                         medve_vida_cue_pose_t *out)
{
    const unsigned duration=medve_vida_cue_duration(motion);
    if (!out || !duration || elapsed<0 || elapsed>duration) return false;
    const double ms=(double)elapsed,u=ms/duration;
    medve_vida_cue_pose_t p={.sx=1,.sy=1};
    switch (motion) {
    case MEDVE_VIDA_CUE_JUMP:
        if (u<1) {
            const double k=(elapsed%820)/820.0;
            const bool land=k<0.08 || k>0.92;
            p.dy=-sin(PI*k)*20;p.sx=land?1.07:0.98;p.sy=land?0.9:1.03;
        }
        break;
    case MEDVE_VIDA_CUE_DANCE: {
        const double k=1-seg(u,0.92,1);
        p.dx=sin(ms/260)*7*k;p.dy=-fabs(cos(ms/260))*5*k;
        p.flip=sin(ms/520)<0;
        p.sx=1+0.05*cos(ms/130)*k;p.sy=1-0.05*cos(ms/130)*k;
        break;
    }
    case MEDVE_VIDA_CUE_SPIN: {
        const double k=seg(u,0.05,0.85);
        const double smooth=k*k*(3-2*k);
        const double c=cos(smooth*4*PI);
        p.sx=fmax(0.14,fabs(c));p.flip=c<0;p.dy=-sin(PI*k)*10;
        break;
    }
    case MEDVE_VIDA_CUE_PARTY: {
        const double h=seg(u,0,0.8)*3;
        if (h<3) {
            const double f=fmod(h,1);
            const bool land=f<0.1 || f>0.9;
            p.dy=-sin(PI*f)*18;p.sx=land?1.08:0.97;p.sy=land?0.88:1.04;
        }
        break;
    }
    case MEDVE_VIDA_CUE_TREMBLE:
        if (u<0.92) {p.dx=(elapsed/45)%2?1.5:-1.5;p.sx=1.03;p.sy=0.95;}
        break;
    case MEDVE_VIDA_CUE_LAUGH:
        if (u<0.9) {p.dy=-fabs(sin(ms/85))*3;p.sx=1+0.04*sin(ms/85);}
        break;
    default: return false;
    }
    *out=p;
    return true;
}

bool medve_vida_party_confetti(uint16_t *pixels,size_t w,size_t h,int cx,int top,int64_t elapsed)
{
    /* vida.py m_comemorar emits confetti through 95% of the move;
     * desenho.py _fx_depois('confete') specifies its palette and motion. */
    if (!pixels || !w || !h || w>INT_MAX || h>INT_MAX ||
        w>(SIZE_MAX/sizeof *pixels)/h || elapsed<0 || elapsed>=MEDVE_VIDA_CONFETTI_END_MS) return false;
#define RGB565(r,g,b) ((uint16_t)(((r)>>3)<<11 | ((g)>>2)<<5 | ((b)>>3)))
    static const uint16_t colors[]={RGB565(226,75,74),RGB565(255,200,32),
        RGB565(58,138,232),RGB565(46,176,96),RGB565(226,80,138)};
#undef RGB565
    for (int i=0;i<10;++i) {
        const double q=fmod((double)elapsed/1300+i*0.1,1);
        const int64_t x=(int64_t)cx+(int)floor((i*37)%64-32+sin(q*6+i)*4+0.5);
        const int64_t y=(int64_t)top+(int)floor(-24+q*60+0.5);
        for (int j=0;j<2;++j) for (int k=0;k<3;++k) {
            if (x+k>=0 && x+k<(int64_t)w && y+j>=0 && y+j<(int64_t)h)
                pixels[(size_t)(y+j)*w+(size_t)(x+k)]=colors[i%5];
        }
    }
    return true;
}
