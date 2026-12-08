/* Sprite geometry from the six corresponding vida.py::MOVES functions. */
#include "vida_companion_motion.h"
#include <math.h>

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
