/* Sprite geometry from the corresponding vida.py::MOVES functions. */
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
    static const unsigned d[]={2460,4200,1800,2600,3000,2600,3600,1800,3200,4600};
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
        if (elapsed<MEDVE_VIDA_COLD_END_MS) {p.dx=(elapsed/45)%2?1.5:-1.5;p.sx=1.03;p.sy=0.95;}
        break;
    case MEDVE_VIDA_CUE_LAUGH:
        if (u<0.9) {p.dy=-fabs(sin(ms/85))*3;p.sx=1+0.04*sin(ms/85);}
        break;
    case MEDVE_VIDA_CUE_LOOK: {
        const bool left=u>0.15 && u<0.5;
        const bool right=u>=0.5 && u<0.85;
        p.dx=left?-2:right?2:0;
        p.sx=left||right?0.94:1;
        p.flip=left;
        break;
    }
    case MEDVE_VIDA_CUE_STARTLE:
        if (u<0.08) {p.sy=0.85;p.sx=1.1;}
        else if (u<0.45) {
            const double k=seg(u,0.08,0.45);
            p.dy=-sin(PI*k)*26;p.sy=1.12-0.12*k;p.sx=0.9+0.1*k;
        } else if (u<0.55) {p.sy=0.86;p.sx=1.1;}
        else if (u<0.8) p.dx=(elapsed/50)%2?0.8:-0.8;
        break;
    case MEDVE_VIDA_CUE_APPROACH: {
        const double a=seg(u,0,0.3),b=seg(u,0.78,1);
        const double k=a*a*(3-2*a)*(1-b*b*(3-2*b));
        p.sx=p.sy=1+0.8*k;
        p.dy=20*k;
        break;
    }
    case MEDVE_VIDA_CUE_HIDE:
        p.hole=u<0.96;
        p.dirt=u<0.12 || (u>=0.75 && u<0.9);
        if (u<0.12) p.sy=0.9+0.1*fabs(sin(ms/70));
        else if (u<0.25) {
            const double k=seg(u,0.12,0.25);
            p.hide=0.8*k*k*(3-2*k);
        } else if (u<0.75) {
            p.hide=0.8-0.25*sin(PI*seg(u,0.38,0.62));
        } else {
            const double k=seg(u,0.75,0.9);
            if (u<0.9) p.hide=0.8*(1-k*k*(3-2*k));
            p.dy=-sin(PI*seg(u,0.75,0.95))*16;
        }
        break;
    default: return false;
    }
    *out=p;
    return true;
}

static bool fx_surface(const uint16_t *pixels,size_t w,size_t h)
{
    return pixels && w && h && w<=INT_MAX && h<=INT_MAX && w<=(SIZE_MAX/sizeof *pixels)/h;
}

static void fx_rect(uint16_t *pixels,size_t w,size_t h,int64_t x,int64_t y,
                    int rw,int rh,uint16_t rgb)
{
    for (int j=0;j<rh;++j) for (int k=0;k<rw;++k) {
        if (x+k>=0 && x+k<(int64_t)w && y+j>=0 && y+j<(int64_t)h)
            pixels[(size_t)(y+j)*w+(size_t)(x+k)]=rgb;
    }
}

bool medve_vida_party_confetti(uint16_t *pixels,size_t w,size_t h,int cx,int top,int64_t elapsed)
{
    /* vida.py m_comemorar emits confetti through 95% of the move;
     * desenho.py _fx_depois('confete') specifies its palette and motion. */
    if (!fx_surface(pixels,w,h) || elapsed<0 || elapsed>=MEDVE_VIDA_CONFETTI_END_MS) return false;
#define RGB565(r,g,b) ((uint16_t)(((r)>>3)<<11 | ((g)>>2)<<5 | ((b)>>3)))
    static const uint16_t colors[]={RGB565(226,75,74),RGB565(255,200,32),
        RGB565(58,138,232),RGB565(46,176,96),RGB565(226,80,138)};
#undef RGB565
    for (int i=0;i<10;++i) {
        const double q=fmod((double)elapsed/1300+i*0.1,1);
        const int64_t x=(int64_t)cx+(int)floor((i*37)%64-32+sin(q*6+i)*4+0.5);
        const int64_t y=(int64_t)top+(int)floor(-24+q*60+0.5);
        fx_rect(pixels,w,h,x,y,3,2,colors[i%5]);
    }
    return true;
}

bool medve_vida_spin_sparkles(uint16_t *pixels,size_t w,size_t h,int cx,int top,
                             double half,int64_t clock_ms,int64_t elapsed)
{
    /* Vida's m_girar turns brilho on only after 70%; desenho.py uses
     * the animation clock (not movement elapsed) for 120 ms alternation. */
    if (!fx_surface(pixels,w,h) || !(half>=0 && half<=INT_MAX) || clock_ms<0 ||
        elapsed<MEDVE_VIDA_SPARKLE_START_MS || elapsed>medve_vida_cue_duration(MEDVE_VIDA_CUE_SPIN))
        return false;
    const unsigned phase=(unsigned)((clock_ms/120)%2);
    for (unsigned i=0;i<4;++i) {
        if (!((phase+i)%2)) continue;
        const double a=i*1.57+0.6;
        const int64_t x=(int64_t)cx+(int64_t)floor(cos(a)*(half+8)+0.5);
        const int64_t y=(int64_t)top+(int64_t)floor(24+sin(a)*(half+4)+0.5);
        fx_rect(pixels,w,h,x-1,y-3,2,6,UINT16_C(0xffff));
        fx_rect(pixels,w,h,x-3,y-1,6,2,UINT16_C(0xffff));
    }
    return true;
}

static void fx_note(uint16_t *pixels,size_t w,size_t h,int64_t x,int64_t y,uint16_t rgb)
{
    /* desenho.py rounds (3, 2.5) to (3, 3) on the Python framebuffer.
     * These are the seven exact filled scanlines for that radius. */
    static const int span[]={1,2,3,3,3,2,1};
    for (int j=0;j<7;++j)
        fx_rect(pixels,w,h,x-2-span[j],y+1+j,2*span[j]+1,1,rgb);
    fx_rect(pixels,w,h,x,y-6,2,10,rgb);
    fx_rect(pixels,w,h,x,y-6,5,2,rgb);
}

bool medve_vida_dance_notes(uint16_t *pixels,size_t w,size_t h,int cx,int top,
                           double half,int64_t elapsed)
{
    if (!fx_surface(pixels,w,h) || !(half>=0 && half<=INT_MAX) || elapsed<0 ||
        elapsed>=medve_vida_cue_duration(MEDVE_VIDA_CUE_DANCE)) return false;
    /* desenho.py _fx_depois('notas'): two cream notes, one-pixel ink shadows. */
    for (int i=0;i<2;++i) {
        const double q=fmod((double)elapsed/1400+i*0.5,1);
        const int64_t x=(int64_t)cx+(int64_t)floor((i?1:-1)*(half+6+q*6)+0.5);
        const int64_t y=(int64_t)top+(int64_t)floor(12-q*26+0.5);
        fx_note(pixels,w,h,x+1,y+1,UINT16_C(0x28e5));
        fx_note(pixels,w,h,x,y,UINT16_C(0xffbd));
    }
    return true;
}

bool medve_vida_tremble_frost(uint16_t *pixels,size_t w,size_t h,int cx,double head,
                              double half,int64_t clock_ms,int64_t elapsed)
{
    if (!fx_surface(pixels,w,h) || !(half>=0 && half<=INT_MAX) ||
        !(head>=INT_MIN && head<=INT_MAX) || clock_ms<0 ||
        elapsed<0 || elapsed>=MEDVE_VIDA_COLD_END_MS) return false;
    /* desenho.py _fx_depois('frio'): alternating dashes and one rising puff.
     * Animation clock drives the dashes; motion elapsed drives the puff. */
    for (int side=-1;side<=1;side+=2)
        for (int j=0;j<3;++j) if ((clock_ms/150+j)%2) {
            const int64_t x=(int64_t)cx+(int64_t)floor(side*(half+4+j*3)+0.5)-(side<0?3:0);
            const int64_t y=(int64_t)floor(head-4+j*8+0.5);
            fx_rect(pixels,w,h,x,y,3,1,UINT16_C(0xa69f));
        }

    const double q=(elapsed%1100)/1100.0;
    if (q<0.6) {
        const int rx=(int)floor(2+q*4+0.5),ry=(int)floor(1.5+q*2.5+0.5);
        /* Symmetric MicroPython framebuffer fill masks for the only four radii. */
        static const int spans[4][4]={{2,2,1,0},{3,3,1,0},{4,3,2,0},{4,4,3,2}};
        const int *row=spans[rx-2+(ry==3)];
        const int64_t x=(int64_t)cx+(int)floor(6+q*10+0.5);
        const int64_t y=(int64_t)floor(head+10-q*8+0.5);
        for (int j=-ry;j<=ry;++j) {
            const int r=row[j<0?-j:j];
            fx_rect(pixels,w,h,x-r,y+j,2*r+1,1,UINT16_C(0xefbf));
        }
    }
    return true;
}

bool medve_vida_approach_breath(uint16_t *pixels,size_t w,size_t h,int cx,double head,int64_t elapsed)
{
    if (!fx_surface(pixels,w,h) || !(head>=INT_MIN && head<=INT_MAX) ||
        elapsed<MEDVE_VIDA_APPROACH_BREATH_BEGIN_MS ||
        elapsed>=MEDVE_VIDA_APPROACH_BREATH_END_MS) return false;
    const int64_t x=(int64_t)cx-14,y=(int64_t)floor(head+2+0.5);
    for (int j=0;j<12;++j) for (int i=j&1;i<28;i+=2)
        fx_rect(pixels,w,h,x+i,y+j,1,1,UINT16_C(0xef9f));
    return true;
}

static void fx_hole_ellipse(uint16_t *pixels,size_t w,size_t h,int cx,int64_t y,
                            int rx,int ry,uint16_t rgb)
{
    for (int j=-ry;j<=ry;++j) {
        const int half=(int)floor(rx*sqrt(1.0-(double)(j*j)/(ry*ry)));
        fx_rect(pixels,w,h,(int64_t)cx-half,y+j,2*half+1,1,rgb);
    }
}

bool medve_vida_hide_hole(uint16_t *pixels,size_t w,size_t h,int cx,int base)
{
    if (!fx_surface(pixels,w,h)) return false;
    fx_hole_ellipse(pixels,w,h,cx,(int64_t)base+1,24,5,UINT16_C(0x61e4));
    fx_hole_ellipse(pixels,w,h,cx,(int64_t)base+1,19,3,UINT16_C(0x3102));
    return true;
}

bool medve_vida_hide_dirt(uint16_t *pixels,size_t w,size_t h,int cx,int base,int64_t elapsed)
{
    medve_vida_cue_pose_t p;
    if (!fx_surface(pixels,w,h) || !medve_vida_cue_pose(MEDVE_VIDA_CUE_HIDE,elapsed,&p) ||
        !p.dirt) return false;
    for (int i=0;i<6;++i) {
        const double q=fmod((double)elapsed/520+i/6.0,1.0);
        const int64_t x=(int64_t)floor(cx+(i%2?1:-1)*(12+q*30)+0.5);
        const int64_t y=(int64_t)floor(base-3-sin(q*PI)*24+0.5);
        fx_rect(pixels,w,h,x,y,3,3,UINT16_C(0x7a65));
    }
    return true;
}
