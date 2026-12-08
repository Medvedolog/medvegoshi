/* Native C coordinator, adapted operation-for-operation from
 * companion/cerebro.py::Cerebro.segundo, _decidir, _executar and
 * _aplicar. Pure deterministic core, not activated in game screens.
 */
#include "snn_cerebro.h"
#include <limits.h>
#include <string.h>

enum {
    AGE_CHILD_SECONDS=7*86400,
    ENERGY_FORCE_SLEEP=200, ENERGY_WAKE=900,
    NOISE_YOUNG=30, NOISE_ADULT=15,
    R_BIG=20, ENERGY_LIMIT_DIRECT=800,
    AFFECTION_LONELY=200,
};
enum {
    T_AWOKE,T_CARE,T_EVENT,T_REWARD,T_BIG,T_PUNISH,T_RECEIVED,T_TOUCH
};
static bool index_named(const char *name,uint16_t *out)
{
    if(!name||!out)return false;
    medve_snn_action_info_t info;
    for(size_t a=0;a<MEDVE_SNN_ACTIONS;++a)
        if(medve_snn_action_info(a,&info) &&
           strcmp(info.name,name)==0){
            *out=(uint16_t)a;
            return true;
        }
    return false;
}
static bool is_request(size_t action)
{
    medve_snn_action_info_t info;
    if(!medve_snn_action_info(action,&info))return false;
    const char *const names[]={
        "pedir_para_carregar","pedir_comida","pedir_carinho",
        "pedir_brincar","pedir_abraco","chamar_baixo",
        "chamar_alto","chamar_atencao_silenciosa"
    };
    for(size_t i=0;i<sizeof(names)/sizeof(names[0]);++i)
        if(strcmp(info.name,names[i])==0)return true;
    return false;
}
static void stamp(medve_snn_cerebro_t *c,int index,int64_t now)
{
    c->event_ms[index]=now;
}
static bool recent(const medve_snn_cerebro_t *c,int index,
                   int64_t now,int32_t window)
{
    return now-c->event_ms[index]<=window;
}
static int32_t get_drive(const medve_snn_drives_t *d,int which)
{
    int32_t value=0;
    (void)medve_snn_drives_get(d,(medve_snn_drive_id_t)which,&value);
    return value;
}
static void context_set(medve_snn_action_context_t *ctx,
                         const char *field,int32_t value)
{
    (void)medve_snn_action_context_set(ctx,field,value);
}
static void build_context(const medve_snn_cerebro_t *c,
                          const medve_snn_sample_t *s,
                          int64_t now,medve_snn_action_context_t *ctx)
{
    const medve_snn_drives_t *d=&c->drives;
    medve_snn_action_context_clear(ctx);
    static const char *const drives[7]={
        "fome","energia","humor","tedio","afeto","curiosidade","estresse"
    };
    for(int k=0;k<7;++k)context_set(ctx,drives[k],get_drive(d,k));
    context_set(ctx,"bateria",s->senses.battery);
    context_set(ctx,"noite",s->senses.night);
    context_set(ctx,"hora",s->senses.minute/60);
    context_set(ctx,"sem_toque",s->senses.seconds_no_touch);
    context_set(ctx,"dormindo",d->sleeping);
    context_set(ctx,"estimulo",c->strong_stimulus);
    context_set(ctx,"acordou",recent(c,T_AWOKE,now,60000));
    context_set(ctx,"comida",s->food);
    context_set(ctx,"carinho",recent(c,T_CARE,now,10000));
    context_set(ctx,"evento",recent(c,T_EVENT,now,5000));
    context_set(ctx,"recompensa",recent(c,T_REWARD,now,10000));
    context_set(ctx,"grande",recent(c,T_BIG,now,5000));
    context_set(ctx,"punicao",recent(c,T_PUNISH,now,30000));
    context_set(ctx,"recebeu",recent(c,T_RECEIVED,now,10000));
    context_set(ctx,"toque",recent(c,T_TOUCH,now,10000));
    context_set(ctx,"deitada",c->last_action==c->action_lie);
    /* Original Python contexto() assumes these two sensors exist.
       Hardware sensor adapters must replace this assumption later. */
    context_set(ctx,"imu",1);
    context_set(ctx,"mic",1);
    context_set(ctx,"voz",s->voice);
    context_set(ctx,"wifi",s->wifi);
    context_set(ctx,"fora",s->outside);
    context_set(ctx,"padrao",s->pattern);
    context_set(ctx,"outra",s->senses.other==2);
    context_set(ctx,"afs",s->afs);
    context_set(ctx,"outra_energia",s->other_energy);
    context_set(ctx,"tocada",s->touched);
    context_set(ctx,"dna_novo",s->dna_new);
}
bool medve_snn_cerebro_init(medve_snn_cerebro_t *c,
                            medve_snn_runtime_t *net,
                            medve_snn_learning_t *learning,
                            medve_snn_encoder_t *encoder,
                            medve_snn_clock_t *clock)
{
    if(!c||!net||!learning||!encoder||!clock||
       net->outputs!=MEDVE_SNN_ACTIONS || learning->net!=net ||
       clock->outputs!=MEDVE_SNN_ACTIONS || !clock->weights ||
       !medve_snn_runtime_validate(net) ||
       !medve_snn_learning_valid(learning))return false;
    uint16_t sleep,wake,lie,food,affection,hide;
    if(!index_named("dormir",&sleep) ||
       !index_named("acordar",&wake) ||
       !index_named("deitar",&lie) ||
       !index_named("pedir_comida",&food) ||
       !index_named("pedir_carinho",&affection) ||
       !index_named("esconder_rosto",&hide))return false;
    memset(c,0,sizeof(*c));
    c->net=net;c->learn=learning;c->encoder=encoder;c->clock=clock;
    medve_snn_drives_init(&c->drives);
    medve_snn_action_state_init(&c->actions);
    medve_snn_reward_init(&c->rewards);
    c->pending_response=-1;
    c->last_action=MEDVE_SNN_ACTION_QUIET;
    c->noise_amplitude=NOISE_YOUNG;
    c->last_second_ms=-1;
    c->action_sleep=sleep;c->action_wake=wake;c->action_lie=lie;
    c->request_food=food;c->request_affection=affection;
    c->hide_face=hide;
    for(size_t i=0;i<MEDVE_CEREBRO_EVENTS;++i)
        c->event_ms[i]=-INT64_C(1000000000000);
    c->ready=true;
    return true;
}
static bool apply_reward(medve_snn_cerebro_t *c,int32_t R,
                         size_t action,const char *reason,int64_t now)
{
    if(!R)return true;
    if(action>=MEDVE_SNN_ACTIONS)return false;
    const int32_t eta=c->age_seconds<AGE_CHILD_SECONDS?4:2;
    if(!medve_snn_learning_reward(c->learn,action,R,eta))return false;
    if(reason && (strcmp(reason,"ignorado")==0 ||
                  strcmp(reason,"som_sem_resposta")==0))
        if(!medve_snn_learning_delayed_reward(c->learn,action,R,eta))
            return false;
    if(c->action_minute[action]!=UINT16_MAX &&
       !medve_snn_clock_reward(c->clock,R,action,
                               c->action_minute[action],eta))return false;
    medve_snn_drives_reward(&c->drives,R);
    stamp(c,R>0?T_REWARD:T_PUNISH,now);
    if(R>=R_BIG)stamp(c,T_BIG,now);
    c->pending_response=R>0?0:2;
    return true;
}
static bool apply_items(medve_snn_cerebro_t *c,
                        const medve_reward_result_t *items,int64_t now)
{
    for(size_t i=0;i<items->count;++i)
        if(!apply_reward(c,items->items[i].value,items->items[i].action,
                         items->items[i].reason,now))return false;
    return true;
}
bool medve_snn_cerebro_event(medve_snn_cerebro_t *c,
                             medve_reward_event_t event,int64_t now)
{
    if(!c||!c->ready||!medve_snn_reward_event_name(event) ||
       now<0 || now>=INT64_MAX-60000)return false;
    if(event==MEDVE_EVENT_CARINHO)stamp(c,T_CARE,now);
    stamp(c,T_EVENT,now);
    if(event==MEDVE_EVENT_CARINHO || event==MEDVE_EVENT_TOQUE ||
       event==MEDVE_EVENT_ESTRELA || event==MEDVE_EVENT_COMIDA){
        stamp(c,T_TOUCH,now);
        c->drives.interacted=true;
    }
    if(event==MEDVE_EVENT_CARINHO || event==MEDVE_EVENT_COMIDA)
        stamp(c,T_RECEIVED,now);
    int32_t current_drives[MEDVE_SNN_DRIVE_COUNT];
    for(int i=0;i<MEDVE_SNN_DRIVE_COUNT;++i)
        current_drives[i]=get_drive(&c->drives,i);
    medve_reward_result_t items;
    if(!medve_snn_reward_event(&c->rewards,event,now,current_drives,&items)||
       !apply_items(c,&items,now))return false;

    switch(event){
    case MEDVE_EVENT_COMIDA:
        medve_snn_drives_add(&c->drives,MEDVE_DRIVE_HUNGER,-400);break;
    case MEDVE_EVENT_JOGO_FIM:
    case MEDVE_EVENT_JOGO_REPETIU:
        medve_snn_drives_add(&c->drives,MEDVE_DRIVE_BOREDOM,-300);break;
    case MEDVE_EVENT_SACUDIDA_FORTE:
        medve_snn_drives_add(&c->drives,MEDVE_DRIVE_STRESS,300);break;
    case MEDVE_EVENT_SHH:
    case MEDVE_EVENT_SACUDIDA_LEVE:
        medve_snn_drives_add(&c->drives,MEDVE_DRIVE_STRESS,150);break;
    case MEDVE_EVENT_BARULHO:
        medve_snn_drives_add(&c->drives,MEDVE_DRIVE_STRESS,100);break;
    case MEDVE_EVENT_NOVIDADE:
        medve_snn_drives_add(&c->drives,MEDVE_DRIVE_CURIOSITY,150);break;
    default:break;
    }
    if(event==MEDVE_EVENT_SACUDIDA_LEVE ||
       event==MEDVE_EVENT_SACUDIDA_FORTE ||
       event==MEDVE_EVENT_CARINHO || event==MEDVE_EVENT_TOQUE ||
       event==MEDVE_EVENT_ESTRELA || event==MEDVE_EVENT_SHH ||
       event==MEDVE_EVENT_COMIDA)c->strong_stimulus=true;
    return true;
}
static void wake_up(medve_snn_cerebro_t *c,int64_t now)
{
    c->drives.sleeping=false;
    medve_snn_actions_unlock(&c->actions);
    stamp(c,T_AWOKE,now);
}
static bool execute(medve_snn_cerebro_t *c,size_t action,
                     const medve_snn_sample_t *s,int64_t now,
                     uint16_t *out,const medve_snn_game_policy_t *policy)
{
    uint8_t cost=0;
    if(!medve_snn_actions_execute(&c->actions,action,now/1000,&cost))
        return false;
    medve_snn_drives_add(&c->drives,MEDVE_DRIVE_ENERGY,
                         -(int32_t)cost*10);
    if(action==c->action_sleep)c->drives.sleeping=true;
    c->last_action=(uint16_t)action;
    c->action_minute[action]=policy&&!policy->clock_known ? UINT16_MAX : (uint16_t)s->senses.minute;
    if(is_request(action) && !medve_snn_learning_mark(c->learn,action))
        return false;
    const bool silent=policy&&!policy->clock_known ? s->senses.night :
        s->senses.minute/60>=22 || s->senses.minute/60<8;
    int32_t cost_reward=0;
    if(!medve_snn_reward_started(&c->rewards,action,now,silent,
                                 &cost_reward) ||
       !apply_reward(c,cost_reward,action,"custo_som",now))
        return false;
    ++c->today[action];
    *out=(uint16_t)action;
    return true;
}
static uint8_t draw8(void *context)
{
    const medve_snn_random_t *random=context;
    return random->get_bits(random->user,8);
}
static bool decide(medve_snn_cerebro_t *c,
                    const medve_snn_sample_t *s,int64_t now,
                    const medve_snn_random_t *random,uint16_t *out,const medve_snn_game_policy_t *policy)
{
    medve_snn_action_context_t context;
    build_context(c,s,now,&context);
    if(policy){
        context_set(&context,"imu",0);
        context_set(&context,"mic",0);
    }
    c->strong_stimulus=false;
    if(!medve_snn_actions_available(&c->actions,&context,
                                    now/1000,c->mask))return false;
    if(policy) {
        for(size_t a=0;a<MEDVE_SNN_ACTIONS;++a)
            if(!policy->allowed[a]) c->mask[a]=0;
        c->mask[MEDVE_SNN_ACTION_QUIET]=1;
    }
    const int32_t amplitude=
        c->drives.values[MEDVE_DRIVE_AFFECTION]>600 ?
        NOISE_ADULT:NOISE_YOUNG;
    if(amplitude!=c->noise_amplitude){
        if(!random->get_noise)return false;
        int16_t *noise=c->net->noise;
        for(size_t k=0;k<1024;++k){
            const int16_t value=random->get_noise(random->user,amplitude);
            if(value<-amplitude||value>amplitude)return false;
            noise[k]=value;
        }
        c->noise_amplitude=(int16_t)amplitude;
    }
    int16_t *direct=c->net->direct;
    memset(direct,0,MEDVE_SNN_ACTIONS*sizeof(*direct));
    if((!policy||policy->clock_known) && !medve_snn_clock_current(c->clock,s->senses.minute,direct))
        return false;
    if(c->drives.values[MEDVE_DRIVE_HUNGER]>ENERGY_LIMIT_DIRECT)
        direct[c->request_food]=500;
    if(c->drives.values[MEDVE_DRIVE_STRESS]>ENERGY_LIMIT_DIRECT)
        direct[c->hide_face]=500;
    if(c->drives.values[MEDVE_DRIVE_AFFECTION]<AFFECTION_LONELY){
        if(direct[c->request_affection]>INT16_MAX-1000)return false;
        direct[c->request_affection]+=1000;
    }
    medve_snn_senses_t encoded=s->senses;
    if(!medve_snn_drives_encoder_values(&c->drives,encoded.drives))
        return false;
    encoded.last_action=c->last_action;
    encoded.response=c->pending_response;
    c->pending_response=-1;
    if(!medve_snn_encoder_encode(c->encoder,&encoded))return false;
    if(policy) medve_snn_encoder_mask_minimal_game(c->encoder,policy->clock_known);

    memset(c->net->count_o,0,MEDVE_SNN_ACTIONS*sizeof(uint16_t));
    uint16_t spikes[MEDVE_SNN_N_IN];
    for(int iteration=0;iteration<MEDVE_CEREBRO_TICKS_PER_SECOND;++iteration){
        size_t count=0;
        if(!medve_snn_encoder_spikes(c->encoder,spikes,MEDVE_SNN_N_IN,
                                      draw8,(void *)random,&count))
            return false;
        if(!medve_snn_runtime_step(c->net,spikes,count,c->mask,
                                    random->get_bits(random->user,4)) ||
           !medve_snn_learning_step(c->learn,spikes,count))return false;
        if(c->net->tick%MEDVE_SNN_HOMEOSTASIS_TICKS==0)
            if(!medve_snn_learning_homeostasis(c->learn))return false;
    }
    c->executed_neural_ticks+=MEDVE_CEREBRO_TICKS_PER_SECOND;
    const size_t action=medve_snn_actions_choose(c->net->count_o,
                                                c->mask,c->net->voltage_o);
    return execute(c,action,s,now,out,policy);
}
bool medve_snn_cerebro_game_second(medve_snn_cerebro_t *c,
                              const medve_snn_sample_t *s,
                              int64_t now,const medve_snn_random_t *random,
                              uint16_t *out,const medve_snn_game_policy_t *policy)
{
    if(!c||!c->ready||!s||!out||!random||!random->get_bits||
       now<0 || now%1000!=0 || now<=c->last_second_ms ||
       c->age_seconds==UINT32_MAX ||
       c->net->tick>INT32_MAX-MEDVE_CEREBRO_TICKS_PER_SECOND ||
       (policy&&!policy->allowed) || s->senses.minute<0||s->senses.minute>1440)return false;
    c->age_seconds++;
    c->minute=s->senses.minute;
    const int64_t second=now/1000;
    c->last_second_ms=now;
    if(second%60==0){
        medve_snn_drives_set_weather(&c->drives,s->senses.weather,
                                     s->senses.has_temperature,
                                     s->senses.temperature_c);
        if(!medve_snn_drives_minute(&c->drives))return false;
    }
    if(second%600==0)
        if(!medve_snn_reward_habituation(&c->rewards))return false;
    if(second%86400==0){
        if(!medve_snn_learning_forget(c->learn) ||
           ((!policy||policy->clock_known) && !medve_snn_clock_forget(c->clock)))return false;
        memcpy(c->yesterday,c->today,sizeof(c->today));
        memset(c->today,0,sizeof(c->today));
    }
    medve_reward_result_t expiration;
    if(!medve_snn_reward_tick(&c->rewards,now,&expiration) ||
       !apply_items(c,&expiration,now))return false;

    if(c->actions.current==c->action_sleep &&
       c->drives.values[MEDVE_DRIVE_ENERGY]>=ENERGY_WAKE)wake_up(c,now);
    if(c->drives.sleeping && c->strong_stimulus &&
       c->drives.values[MEDVE_DRIVE_ENERGY]>=ENERGY_FORCE_SLEEP){
        wake_up(c,now);
        c->strong_stimulus=false;
        return execute(c,c->action_wake,s,now,out,policy);
    }
    if(c->drives.sleeping)c->strong_stimulus=false;
    if(medve_snn_actions_locked(&c->actions,second) &&
       !(c->strong_stimulus&&!c->drives.sleeping)){
        c->net->tick+=MEDVE_CEREBRO_TICKS_PER_SECOND;
        *out=c->actions.current;
        return true;
    }
    if(c->drives.values[MEDVE_DRIVE_ENERGY]<ENERGY_FORCE_SLEEP)
        return execute(c,c->action_sleep,s,now,out,policy);
    return decide(c,s,now,random,out,policy);
}


bool medve_snn_cerebro_second(medve_snn_cerebro_t *c,
                              const medve_snn_sample_t *s,int64_t now,
                              const medve_snn_random_t *random,uint16_t *out)
{
    return medve_snn_cerebro_game_second(c,s,now,random,out,NULL);
}
