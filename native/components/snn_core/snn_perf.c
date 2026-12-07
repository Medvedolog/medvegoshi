#include "snn_perf.h"
#include <limits.h>
#include <string.h>
void medve_snn_perf_init(medve_snn_perf_t *state)
{
    if(state)memset(state,0,sizeof(*state));
}
bool medve_snn_perf_add(medve_snn_perf_t *state,uint32_t us)
{
    if(!state||us>UINT32_C(10000000))return false;
    state->samples[state->next]=us;
    state->next=(uint8_t)((state->next+1)%MEDVE_SNN_PERF_WINDOW);
    if(state->used<MEDVE_SNN_PERF_WINDOW)++state->used;
    if(state->observed!=UINT32_MAX)++state->observed;
    if(us>MEDVE_SNN_BUDGET_US && state->missed_budget!=UINT32_MAX)
        ++state->missed_budget;
    state->last_us=us;
    return true;
}
bool medve_snn_perf_read(const medve_snn_perf_t *state,
                         medve_snn_perf_stats_t *out)
{
    if(!state||!out)return false;
    medve_snn_perf_stats_t info={
        .count=state->observed,
        .missed_budget=state->missed_budget,
        .last_us=state->last_us
    };
    uint32_t sorted[MEDVE_SNN_PERF_WINDOW]={0};
    uint64_t sum=0;
    for(uint8_t i=0;i<state->used;++i){
        const uint32_t value=state->samples[i];
        sum+=value;
        if(value>info.worst_us)info.worst_us=value;
        sorted[i]=value;
    }
    for(uint8_t i=1;i<state->used;++i){
        const uint32_t key=sorted[i];
        uint8_t j=i;
        while(j>0&&sorted[j-1]>key){
            sorted[j]=sorted[j-1];
            --j;
        }
        sorted[j]=key;
    }
    if(state->used){
        info.mean_us=(uint32_t)(sum/state->used);
        const uint32_t rank=((uint32_t)state->used*95u+99u)/100u;
        info.p95_us=sorted[rank-1u];
    }
    *out=info;
    return true;
}
