/* Actual production C action router + 32-sample perf rolling stats.
 * No LVGL/Pip/ESP-IDF or user Flash writes.
 */
#include "snn_action_route.h"
#include "snn_auto_gate.h"
#include "snn_expression.h"
#include "snn_perf.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t index_of(const char *name)
{
    medve_snn_expression_t expr;
    for(size_t a=0;a<100;++a){
        assert(medve_snn_expression_get(a,&expr));
        if(strcmp(expr.name,name)==0)return a;
    }
    assert(!"Original source action not found");
    return 100;
}
int main(void)
{
    medve_snn_route_gate_t gate;
    medve_snn_route_t route;
    for(size_t a=0;a<100;++a){
        medve_snn_route_gate_init(&gate);
        assert(medve_snn_route_prepare(&gate,a,100000,100010,
                                       true,true,false,&route));
        medve_snn_expression_t expr;
        assert(medve_snn_expression_get(a,&expr));
        assert(route.action==a);
        assert(strcmp(route.name,expr.name)==0);
        assert(route.source_movement==expr.movement);
        assert(route.source_speech==expr.speech);
        assert(route.source_sound==expr.sound);
        assert(route.voice==MEDVE_SNN_VOICE_NONE);
        assert(route.duration_ms<=2000);
        /* Never replay a stale action or bypass explicit user click. */
        medve_snn_route_t unchanged=route;
        assert(!medve_snn_route_prepare(&gate,a,100000,100020,
                                        true,true,false,&route));
        assert(memcmp(&route,&unchanged,sizeof(route))==0);
        assert(!medve_snn_route_prepare(&gate,a,105000,105001,
                                        true,false,true,&route));
        assert(memcmp(&route,&unchanged,sizeof(route))==0);
    }
    medve_snn_route_gate_init(&gate);
    memset(&route,0xC3,sizeof(route));
    medve_snn_route_t sentinel=route;
    assert(!medve_snn_route_prepare(&gate,100,10,20,true,true,true,&route));
    assert(!medve_snn_route_prepare(&gate,4,10,20,false,true,true,&route));
    assert(!medve_snn_route_prepare(&gate,4,10,20,true,false,true,&route));
    assert(!medve_snn_route_prepare(&gate,4,10,5011,true,true,true,&route));
    assert(!medve_snn_route_prepare(&gate,4,-2,20,true,true,true,&route));
    assert(!medve_snn_route_prepare(&gate,4,30,20,true,true,true,&route));
    assert(memcmp(&route,&sentinel,sizeof(route))==0);
    assert(!gate.has_shown);

    const size_t eating=index_of("comer");
    assert(medve_snn_route_prepare(&gate,eating,1000,1010,
                                   true,true,true,&route));
    assert(route.voice==MEDVE_SNN_VOICE_NOM);
    assert(route.pose==MEDVE_SNN_POSE_CURIOUS);
    assert(!medve_snn_route_prepare(&gate,index_of("rir"),
                                    2200,2400,true,true,true,&route));
    assert(medve_snn_route_prepare(&gate,index_of("rir"),
                                   2500,2600,true,true,true,&route));
    assert(route.voice==MEDVE_SNN_VOICE_HAPPY);
    assert(route.pose==MEDVE_SNN_POSE_HAPPY);
    medve_snn_route_gate_init(&gate);
    assert(medve_snn_route_prepare(&gate,index_of("dar_presente"),
                                   0,1,true,true,true,&route));
    /* Source 'moeda' does not exist in Pip voice.c => silence. */
    assert(route.voice==MEDVE_SNN_VOICE_NONE);
    medve_snn_route_gate_init(&gate);
    assert(medve_snn_route_prepare(&gate,index_of("dormir"),
                                   0,1,true,true,true,&route));
    assert(route.source_movement==NULL);
    assert(route.pose==MEDVE_SNN_POSE_NONE);

    /* Experimental auto visual cues require a real post-consent owner
     * event and must NEVER inherit manual click/audio permission. */
    medve_snn_auto_gate_t auto_gate;
    medve_snn_auto_gate_start(&auto_gate,1000);
    memset(&route,0xC3,sizeof(route));
    sentinel=route;
    const size_t smile=index_of("rir");
    assert(!medve_snn_auto_prepare(&auto_gate,smile,5000,2000,5200,
                                    true,false,&route));
    assert(!medve_snn_auto_prepare(&auto_gate,smile,5000,2000,5200,
                                    false,true,&route));
    assert(!medve_snn_auto_prepare(&auto_gate,smile,5000,900,5200,
                                    true,true,&route));
    assert(!medve_snn_auto_prepare(&auto_gate,smile,4300,2000,4400,
                                    true,true,&route));
    assert(!medve_snn_auto_prepare(&auto_gate,smile,1000,2000,5100,
                                    true,true,&route));
    assert(!medve_snn_auto_prepare(&auto_gate,smile,5000,2000,8001,
                                    true,true,&route));
    assert(!medve_snn_auto_prepare(&auto_gate,index_of("dormir"),
                                    5000,2000,5200,true,true,&route));
    assert(memcmp(&route,&sentinel,sizeof(route))==0);
    assert(medve_snn_auto_prepare(&auto_gate,smile,5000,2000,5200,
                                   true,true,&route));
    assert(route.voice==MEDVE_SNN_VOICE_NONE);
    assert(route.duration_ms==1200);
    assert(route.pose==MEDVE_SNN_POSE_HAPPY);
    assert(!medve_snn_auto_prepare(&auto_gate,smile,6000,2000,6500,
                                    true,true,&route)); /* same touch */
    assert(!medve_snn_auto_prepare(&auto_gate,smile,9500,6900,9700,
                                    true,true,&route)); /* cooldown */
    medve_snn_auto_gate_start(&auto_gate,12000);
    assert(!medve_snn_auto_prepare(&auto_gate,smile,12500,11500,15000,
                                    true,true,&route)); /* old touch */
    assert(medve_snn_auto_prepare(&auto_gate,smile,15000,13000,15700,
                                   true,true,&route));
    assert(route.voice==MEDVE_SNN_VOICE_NONE);

    unsigned safe_actions=0;
    for(size_t i=0;i<100;++i){
        medve_snn_auto_gate_start(&auto_gate,1000);
        if(medve_snn_auto_prepare(&auto_gate,i,5000,2000,5200,
                                   true,true,&route)){
            assert(route.voice==MEDVE_SNN_VOICE_NONE);
            assert(route.duration_ms<=1200);
            assert(route.pose!=MEDVE_SNN_POSE_NONE);
            ++safe_actions;
        }
    }
    assert(safe_actions>0 && safe_actions<100);
    puts("OK: opt-in 100-action visual-only auto filter, fresh owner event, "
         "cooldown, consent, silence, disabled modes");

    medve_snn_perf_t perf;
    medve_snn_perf_stats_t stat;
    medve_snn_perf_init(&perf);
    assert(medve_snn_perf_read(&perf,&stat));
    assert(stat.count==0&&stat.mean_us==0&&stat.p95_us==0);
    assert(!medve_snn_perf_add(NULL,1));
    assert(!medve_snn_perf_add(&perf,10000001));
    assert(stat.count==0);
    for(uint32_t i=1;i<=32;i++)
        assert(medve_snn_perf_add(&perf,i*100));
    assert(medve_snn_perf_read(&perf,&stat));
    assert(stat.count==32&&stat.mean_us==1650);
    assert(stat.p95_us==3100&&stat.worst_us==3200);
    assert(stat.missed_budget==0&&stat.last_us==3200);
    assert(medve_snn_perf_add(&perf,800000));
    assert(medve_snn_perf_read(&perf,&stat));
    assert(stat.count==33&&stat.worst_us==800000);
    assert(stat.missed_budget==1);
    assert(stat.p95_us==3200);
    assert(stat.mean_us==(800000+52700)/32);
    puts("OK: 100 original C action routes, manual permission/freshness/"
         "cooldown/sound gates, no unsupported sound, rolling mean/p95/"
         "worst with deadline misses");
    return 0;
}
