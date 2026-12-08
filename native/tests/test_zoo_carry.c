#include "zoo_carry.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    size_t tested=0;
    for(int dx=-240;dx<=240;dx+=6)
        for(int dy=-160;dy<=160;dy+=8) {
            medve_zoo_carry_t s={0};
            medve_carry_pose_t p;
            assert(medve_carry_begin(&s,1000,120,104,121,90));
            assert(!medve_carry_begin(&s,1000,120,104,121,90));
            medve_carry_drag(&s,1050,121+dx,90+dy);
            assert(medve_carry_pose(&s,1900,104,&p) && !p.speak);
            assert(medve_carry_pose(&s,1901,104,&p) && p.speak);
            assert(medve_carry_pose(&s,1902,104,&p) && !p.speak);
            assert(p.x==medve_carry_clamp(120+dx,24,216) && p.sy==1.07);
            assert(fabs(p.dy-(fmin(0,dy)-fabs(sin(1902/180.0))))<1e-10);
            int x;
            assert(medve_carry_release(&s,1911,104,&x));
            assert(x==medve_carry_clamp(120+dx,40,165));
            assert(!medve_carry_release(&s,1912,104,&x));
            if(dy<-4) {
                for(int dt=0;dt<500 && s.phase==MEDVE_CARRY_FALL;++dt) {
                    const double y=dy+0.0012*dt*dt;
                    medve_carry_advance(&s,1911+dt);
                    assert(medve_carry_pose(&s,1911+dt,104,&p));
                    if(y<0)assert(p.x==x && fabs(p.dy-y)<1e-10);
                    else assert(s.phase==MEDVE_CARRY_LAND && p.sy==0.82);
                }
            }
            assert(s.phase==MEDVE_CARRY_LAND);
            const int64_t land=s.at;
            assert(medve_carry_pose(&s,land+210,104,&p) && fabs(p.sy-0.82)<1e-10);
            assert(medve_carry_pose(&s,land+420,104,&p) && !p.fright);
            medve_carry_advance(&s,land+700);
            assert(!medve_carry_pose(&s,land+700,104,&p));
            ++tested;
        }
    medve_zoo_carry_t shaken={0};
    medve_carry_pose_t p;
    assert(medve_carry_begin(&shaken,1000,120,104,121,90));
    for(unsigned i=0;i<4;++i)
        medve_carry_drag(&shaken,1050+100*i,(i%2)?114:128,90);
    assert(medve_carry_pose(&shaken,1350,104,&p) && p.shaking);
    assert(medve_carry_pose(&shaken,1649,104,&p) && p.shaking);
    assert(medve_carry_pose(&shaken,1650,104,&p) && !p.shaking);
    assert(!p.flip);
    medve_carry_cancel(&shaken);
    assert(medve_carry_begin(&shaken,1000,120,104,121,90));
    for(unsigned i=0;i<4;++i)
        medve_carry_drag(&shaken,1050+400*i,(i%2)?114:128,90);
    assert(medve_carry_pose(&shaken,2250,104,&p) && !p.shaking);
    medve_zoo_carry_t cancelled={0};
    int placed;
    assert(medve_carry_begin(&cancelled,1000,120,104,120,50));
    medve_carry_cancel(&cancelled);
    assert(!medve_carry_release(&cancelled,1100,104,&placed));
    printf("Zoo carry: %zu position cases, original fall/landing geometry and cancellation\n",tested);
    return 0;
}
