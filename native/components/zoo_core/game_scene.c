/* C port of the original desenho.py FASES, ceu() and chao() scene
 * primitives. Six source RGB palettes, sky bands, sun/moon, moving clouds,
 * mountains, near hills, lake and grass. No synthetic image assets.
 * Geometry is mapped from original width 240 / sky-ground y 0..240 into
 * the native 220x176 pet canvas. Weather/RTC remain unported.
 */
#include "game_scene.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t r, g, b; } rgb_t;
typedef struct {
    rgb_t sky[3], grass, grass_dark, lake, far, near;
    bool stars;
} landscape_t;

/* Exact color triplets from desenho.py:344-356. */
static const landscape_t scenes[MEDVE_SCENE_PHASE_COUNT] = {
    {{{14,18,52},{22,28,70},{34,42,92}}, {24,74,52}, {16,52,38},
     {36,64,120}, {26,32,78}, {22,60,48}, true},
    {{{236,150,130},{250,176,130},{255,214,170}}, {70,160,90}, {44,116,66},
     {130,180,220}, {196,134,150}, {60,140,80}, false},
    {{{92,178,248},{130,200,250},{170,222,252}}, {46,176,96}, {30,124,66},
     {90,170,235}, {110,180,210}, {40,150,84}, false},
    {{{236,110,96},{250,150,90},{255,204,130}}, {60,150,86}, {36,106,60},
     {240,160,120}, {186,104,120}, {50,130,74}, false},
    {{{52,44,104},{90,68,132},{160,104,140}}, {36,100,66}, {24,70,48},
     {84,80,150}, {72,58,120}, {30,84,58}, true},
    {{{14,18,52},{18,24,62},{28,34,80}}, {20,70,45}, {14,50,34},
     {30,60,110}, {20,26,68}, {18,56,42}, true}
};

static medve_scene_phase_t current_phase = MEDVE_SCENE_DAY;

medve_scene_phase_t medve_scene_current(void) { return current_phase; }
void medve_scene_set(medve_scene_phase_t p)
{
    if ((int)p >= 0 && (int)p < MEDVE_SCENE_PHASE_COUNT) current_phase = p;
}
void medve_scene_next(int direction)
{
    int p = (int)current_phase + (direction < 0 ? -1 : 1);
    if (p < 0) p = MEDVE_SCENE_PHASE_COUNT - 1;
    if (p >= MEDVE_SCENE_PHASE_COUNT) p = 0;
    current_phase = (medve_scene_phase_t)p;
}
const char *medve_scene_name(medve_scene_phase_t p)
{
    static const char *const names[MEDVE_SCENE_PHASE_COUNT] = {
        "Ночь", "Рассвет", "День", "Закат", "Сумерки", "Поздняя ночь"
    };
    return (int)p >= 0 && (int)p < MEDVE_SCENE_PHASE_COUNT ? names[p] : NULL;
}

static rgb_t mix(rgb_t a, rgb_t b)
{
    return (rgb_t){(uint8_t)(((int)a.r+b.r)/2),
                   (uint8_t)(((int)a.g+b.g)/2),
                   (uint8_t)(((int)a.b+b.b)/2)};
}
static rgb_t light(rgb_t c, unsigned fraction)
{
    /* Simple brighten(towards white), fraction in percent. */
    return (rgb_t){(uint8_t)(c.r + (255-c.r)*fraction/100),
                   (uint8_t)(c.g + (255-c.g)*fraction/100),
                   (uint8_t)(c.b + (255-c.b)*fraction/100)};
}
static uint16_t c565(rgb_t c)
{
    return (uint16_t)(((uint16_t)(c.r>>3)<<11) |
                      ((uint16_t)(c.g>>2)<<5) | (c.b>>3));
}
typedef struct { uint16_t *px; int w,h; } painter_t;
static int sx(const painter_t *p, int x) { return x*p->w/240; }
static int sy(const painter_t *p, int y) { return y*p->h/240; }
static void dot(const painter_t *p, int x, int y, uint16_t color)
{
    if (x>=0 && y>=0 && x<p->w && y<p->h)
        p->px[(size_t)y*(size_t)p->w+(size_t)x]=color;
}
static void fill(painter_t *p, int x0,int y0,int x1,int y1,uint16_t color)
{
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>p->w)x1=p->w;
    if(y1>p->h)y1=p->h;
    for(int y=y0;y<y1;y++)
        for(int x=x0;x<x1;x++) p->px[(size_t)y*(size_t)p->w+(size_t)x]=color;
}
static void ell(painter_t *p,int cx,int cy,int rx,int ry,uint16_t color)
{
    if(rx<1)rx=1;
    if(ry<1)ry=1;
    int x0=cx-rx,x1=cx+rx,y0=cy-ry,y1=cy+ry;
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>=p->w)x1=p->w-1;
    if(y1>=p->h)y1=p->h-1;
    for(int y=y0;y<=y1;y++){
        int64_t dy=(int64_t)(y-cy)*(y-cy)*rx*rx;
        int64_t rhs=(int64_t)rx*rx*ry*ry;
        for(int x=x0;x<=x1;x++){
            int64_t dx=(int64_t)(x-cx)*(x-cx)*ry*ry;
            if(dx+dy<=rhs)dot(p,x,y,color);
        }
    }
}
static void triangle(painter_t *p,int x0,int y0,int x1,int y1,
                     int x2,int y2,uint16_t col)
{
    /* Edge functions, tolerant to both winding orders. */
    int lo_x=x0<x1?x0:x1,hi_x=x0>x1?x0:x1;
    int lo_y=y0<y1?y0:y1,hi_y=y0>y1?y0:y1;
    if(x2<lo_x)lo_x=x2;
    if(x2>hi_x)hi_x=x2;
    if(y2<lo_y)lo_y=y2;
    if(y2>hi_y)hi_y=y2;
    if(lo_x<0)lo_x=0;
    if(lo_y<0)lo_y=0;
    if(hi_x>=p->w)hi_x=p->w-1;
    if(hi_y>=p->h)hi_y=p->h-1;
    int winding=(x1-x0)*(y2-y0)-(y1-y0)*(x2-x0);
    if(!winding)return;
    for(int y=lo_y;y<=hi_y;y++)for(int x=lo_x;x<=hi_x;x++){
        int a=(x1-x0)*(y-y0)-(y1-y0)*(x-x0);
        int b=(x2-x1)*(y-y1)-(y2-y1)*(x-x1);
        int c=(x0-x2)*(y-y2)-(y0-y2)*(x-x2);
        if(winding>0?(a>=0&&b>=0&&c>=0):(a<=0&&b<=0&&c<=0))
            dot(p,x,y,col);
    }
}
static void line(painter_t *p,int x0,int y0,int x1,int y1,uint16_t col)
{
    int dx=abs(x1-x0),sx0=x0<x1?1:-1,dy=-abs(y1-y0),sy0=y0<y1?1:-1;
    int err=dx+dy;
    for(;;){
        dot(p,x0,y0,col);
        if(x0==x1&&y0==y1)break;
        int e2=err*2;
        if(e2>=dy){err+=dy;x0+=sx0;}
        if(e2<=dx){err+=dx;y0+=sy0;}
    }
}
static void cloud(painter_t *p,int x,int y,uint16_t color)
{
    ell(p,sx(p,x),sy(p,y),sx(p,12),sy(p,6),color);
    ell(p,sx(p,x-8),sy(p,y+2),sx(p,8),sy(p,5),color);
    ell(p,sx(p,x+9),sy(p,y+2),sx(p,8),sy(p,5),color);
}
static void tuft(painter_t *p,int x,int y,uint16_t color)
{
    for(int dx=-4;dx<=4;dx+=4)
        line(p,sx(p,x+dx/2),sy(p,y),sx(p,x+dx),sy(p,y-(dx?8:11)),color);
}

bool medve_scene_render(uint16_t *dst,int width,int height,
                        medve_scene_phase_t phase,uint32_t t_ms)
{
    if(!dst || width<40 || width>320 || height<40 || height>320 ||
       (int)phase<0 || (int)phase>=MEDVE_SCENE_PHASE_COUNT)return false;
    painter_t p={dst,width,height};
    const landscape_t *s=&scenes[phase];
    rgb_t strips[4]={s->sky[0],s->sky[1],mix(s->sky[1],s->sky[2]),s->sky[2]};
    const int cuts[]={0,60,110,150,196};
    for(int i=0;i<4;i++)fill(&p,0,sy(&p,cuts[i]),width,
                              sy(&p,cuts[i+1]),c565(strips[i]));
    if(s->stars){
        for(int i=0;i<30;i++){
            int flick=(int)(t_ms/(uint32_t)(380+i*61)+i*7)%(3+i%3);
            if(flick){
                int x=(i*53+11)%240,y=34+(i*37)%120;
                dot(&p,sx(&p,x),sy(&p,y),0xffff);
            }
        }
    }
    const double hours[]={2.0,6.0,12.0,17.8,19.2,22.0};
    const double h=hours[phase],pi=3.141592653589793;
    if(h>=6.0 && h<18.0){
        double a=(h-6.0)/12.0*pi;
        int x=(int)lround(120.0-100.0*cos(a));
        int y=(int)lround(170.0-105.0*sin(a));
        ell(&p,sx(&p,x),sy(&p,y),sx(&p,12),sy(&p,12),c565((rgb_t){255,195,40}));
        ell(&p,sx(&p,x),sy(&p,y),sx(&p,11),sy(&p,11),c565((rgb_t){255,220,60}));
    }else{
        double a=fmod(h-18.0+24.0,24.0)/12.0*pi;
        int x=(int)lround(120.0-100.0*cos(a));
        int y=(int)lround(170.0-105.0*sin(a));
        ell(&p,sx(&p,x),sy(&p,y),sx(&p,15),sy(&p,15),c565(light(s->sky[0],12)));
        ell(&p,sx(&p,x),sy(&p,y),sx(&p,9),sy(&p,9),c565((rgb_t){240,240,220}));
        ell(&p,sx(&p,x+4),sy(&p,y-3),sx(&p,8),sy(&p,8),c565(s->sky[0]));
    }
    if(!s->stars){
        uint16_t color=c565(light(s->sky[1],60));
        cloud(&p,(int)((t_ms/220u)%320u)-40,46,color);
        cloud(&p,(int)((t_ms/300u+150u)%320u)-40,72,color);
    }

    /* Far mountains and snowy summits from desenho.py::ceu(). */
    uint16_t far=c565(s->far),snow=c565(light(s->far,50));
    triangle(&p,sx(&p,-10),sy(&p,196),sx(&p,40),sy(&p,144),
             sx(&p,90),sy(&p,196),far);
    triangle(&p,sx(&p,70),sy(&p,196),sx(&p,125),sy(&p,130),
             sx(&p,180),sy(&p,196),far);
    triangle(&p,sx(&p,150),sy(&p,196),sx(&p,198),sy(&p,152),
             sx(&p,250),sy(&p,196),far);
    triangle(&p,sx(&p,118),sy(&p,139),sx(&p,125),sy(&p,130),
             sx(&p,132),sy(&p,139),snow);
    triangle(&p,sx(&p,34),sy(&p,151),sx(&p,40),sy(&p,144),
             sx(&p,46),sy(&p,151),snow);

    /* Near hills are visible above the original y=196 ground line. */
    ell(&p,sx(&p,40),sy(&p,204),sx(&p,90),sy(&p,24),c565(s->near));
    ell(&p,sx(&p,200),sy(&p,206),sx(&p,80),sy(&p,20),c565(s->near));

    fill(&p,0,sy(&p,196),width,height,c565(s->grass));
    fill(&p,0,sy(&p,224),width,height,c565(s->grass_dark));
    ell(&p,sx(&p,202),sy(&p,214),sx(&p,35),sy(&p,10),c565(light(s->lake,12)));
    ell(&p,sx(&p,202),sy(&p,214),sx(&p,34),sy(&p,9),c565(s->lake));
    int ripple=(int)(t_ms/500u)%3;
    ell(&p,sx(&p,214+ripple*3),sy(&p,216),sx(&p,3+ripple),1,
        c565(light(s->lake,40)));
    for(int i=0;i<4;i++)tuft(&p,(int[]){18,44,96,150}[i],200,c565(s->grass_dark));
    for(int i=0;i<5;i++)tuft(&p,(int[]){12,60,118,176,226}[i],235,c565(s->grass));
    return true;
}

bool medve_scene_compose(uint16_t *animal,const uint16_t *background,
                         int width,int height)
{
    if(!animal||!background||animal==background||width<40||width>320||
       height<40||height>320)return false;
    size_t count=(size_t)width*(size_t)height;
    for(size_t i=0;i<count;i++)if(animal[i]==0)animal[i]=background[i];
    return true;
}

static int wrap_offset(unsigned origin,uint32_t offset,unsigned period)
{
    return (int)((origin+period-offset%period)%period);
}
static void trail_tree(painter_t *p,int x,int foot,int size,uint16_t leaves)
{
    fill(p,sx(p,x-2),sy(p,foot-size),sx(p,x+2),sy(p,foot),0x6a83);
    ell(p,sx(p,x),sy(p,foot-size),sx(p,size/2),sy(p,size),leaves);
    ell(p,sx(p,x-4),sy(p,foot-size-4),sx(p,size/3),sy(p,size/2),leaves);
}

bool medve_scene_explore(uint16_t *dst,int width,int height,
                         medve_scene_phase_t phase,uint32_t t_ms,uint32_t offset)
{
    if (!medve_scene_render(dst,width,height,phase,t_ms)) return false;
    painter_t p={dst,width,height};
    const landscape_t *s=&scenes[phase];
    for (unsigned i=0;i<6;++i)
        trail_tree(&p,wrap_offset(i*60,offset/2,300)-30,196,10,c565(s->far));
    fill(&p,0,sy(&p,196),width,height,c565(s->grass));
    for (int x=-(int)(offset%16);x<240;x+=16)
        fill(&p,sx(&p,x),sy(&p,212),sx(&p,x+8),sy(&p,218),c565(s->grass_dark));
    for (unsigned i=0;i<4;++i)
        trail_tree(&p,wrap_offset(i*90,offset,320)-40,196,16,c565(s->near));
    const int post=wrap_offset(200,offset,320)-40;
    fill(&p,sx(&p,post),sy(&p,171),sx(&p,post+3),sy(&p,196),0x7b84);
    fill(&p,sx(&p,post-9),sy(&p,165),sx(&p,post+12),sy(&p,175),0xc4e8);
    return true;
}
