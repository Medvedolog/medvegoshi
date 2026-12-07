/* Exact event credit / habituation logic from companion/reward.py.
 * All integer division of negative values uses Python floor semantics.
 * This module is independent of learned CAPB persistence and UI.
 */
#include "snn_reward.h"
#include <limits.h>
#include <string.h>

enum {
    R_ESTRELA = 20, R_CARINHO = 10, R_COMIDA = 15,
    R_RESPONDEU = 8, R_JOGO = 12, R_JOGO_REPETIU = 5,
    R_SOCIAL = 5, R_TOQUE_QUIETA = -2, R_IGNORADO = -5,
    R_SOM_SEM_RESPOSTA = -6, R_SOM_SILENCIO = -10,
    R_SHH = -15, R_SACUDIDA_LEVE = -8,
    R_SACUDIDA_FORTE = -12, R_DESLIGOU = -4,
    R_CUSTO_SOM = -3, JANELA_CARINHO = 3000,
    JANELA_RESPOSTA = 10000, JANELA_IGNORADO = 60000,
    JANELA_SOM = 30000, JANELA_DESLIGOU = 5000,
    HABITUA_MIN = 10, FISIO = 1, D_FOME = 0,
    D_TEDIO = 3, D_AFETO = 4,
};
static const char *const event_names[MEDVE_EVENT_COUNT] = {
    "estrela", "carinho", "jogo_fim", "jogo_repetiu",
    "social_ok", "shh", "sacudida_leve", "sacudida_forte",
    "desligou", "comida", "toque", "barulho", "novidade", "other",
};
const char *medve_snn_reward_event_name(medve_reward_event_t event)
{
    return (int)event >= 0 && (int)event < MEDVE_EVENT_COUNT ?
           event_names[event] : NULL;
}
static int64_t floor_div(int64_t a, int64_t b)
{
    const int64_t q = a/b, rem = a%b;
    return q - (rem != 0 && ((a < 0) != (b < 0)));
}
static bool named(size_t action, const char *name)
{
    medve_snn_action_info_t a;
    return medve_snn_action_info(action,&a) &&
           strcmp(a.name,name)==0;
}
static bool requested(size_t action)
{
    static const char *const names[] = {
        "pedir_para_carregar", "pedir_comida", "pedir_carinho",
        "pedir_brincar", "pedir_abraco", "chamar_baixo",
        "chamar_alto", "chamar_atencao_silenciosa",
    };
    for(size_t i=0;i<sizeof(names)/sizeof(names[0]);i++)
        if(named(action,names[i]))return true;
    return false;
}
static bool called(size_t action)
{
    return named(action,"chamar_baixo") ||
           named(action,"chamar_alto") ||
           named(action,"chamar_atencao_silenciosa");
}
static bool touch_event(medve_reward_event_t e)
{
    return e==MEDVE_EVENT_CARINHO || e==MEDVE_EVENT_ESTRELA ||
           e==MEDVE_EVENT_TOQUE || e==MEDVE_EVENT_COMIDA ||
           e==MEDVE_EVENT_JOGO_FIM || e==MEDVE_EVENT_JOGO_REPETIU;
}
static bool direct_touch(medve_reward_event_t e)
{
    return e==MEDVE_EVENT_CARINHO || e==MEDVE_EVENT_ESTRELA ||
           e==MEDVE_EVENT_TOQUE;
}
static bool unconditional(medve_reward_event_t e)
{
    return e==MEDVE_EVENT_JOGO_FIM || e==MEDVE_EVENT_JOGO_REPETIU ||
           e==MEDVE_EVENT_SOCIAL_OK || e==MEDVE_EVENT_SACUDIDA_FORTE;
}
static int32_t raw_event_reward(medve_reward_event_t e)
{
    switch(e) {
    case MEDVE_EVENT_ESTRELA: return R_ESTRELA;
    case MEDVE_EVENT_CARINHO: return R_CARINHO;
    case MEDVE_EVENT_JOGO_FIM: return R_JOGO;
    case MEDVE_EVENT_JOGO_REPETIU: return R_JOGO+R_JOGO_REPETIU;
    case MEDVE_EVENT_SOCIAL_OK: return R_SOCIAL;
    case MEDVE_EVENT_SHH: return R_SHH;
    case MEDVE_EVENT_SACUDIDA_LEVE: return R_SACUDIDA_LEVE;
    case MEDVE_EVENT_SACUDIDA_FORTE: return R_SACUDIDA_FORTE;
    case MEDVE_EVENT_DESLIGOU: return R_DESLIGOU;
    default: return 0;
    }
}
static void add(medve_reward_result_t *r,int32_t reward,
                size_t action,const char *reason)
{
    if(r->count < MEDVE_REWARD_MAX_EVENTS) {
        medve_reward_item_t *item=&r->items[r->count++];
        item->value=reward; item->action=(uint16_t)action;
        item->reason=reason;
    }
}
void medve_snn_reward_init(medve_snn_reward_t *r)
{
    if(!r)return;
    memset(r,0,sizeof(*r));
    r->started_ms=-INT64_C(1000000000);
    r->last_reason="";
}
bool medve_snn_reward_habituation(medve_snn_reward_t *r)
{
    if(!r)return false;
    for(size_t i=0;i<MEDVE_SNN_ACTIONS;i++){
        uint32_t n=r->recent[i];
        n -= n/6u + (n>0 && n<6u ? 1u : 0u);
        r->recent[i]=(uint16_t)n;
    }
    return true;
}
bool medve_snn_reward_started(medve_snn_reward_t *r,size_t action,
                              int64_t now,bool quiet_hours,
                              int32_t *intrinsic)
{
    medve_snn_action_info_t info;
    if(!r||!intrinsic||!medve_snn_action_info(action,&info)||
       now < 0 || now > INT64_MAX-JANELA_IGNORADO ||
       r->recent[action] > UINT16_MAX-HABITUA_MIN)return false;
    const uint16_t n=(uint16_t)(info.category==FISIO ? 0:
                                r->recent[action]/10u);
    r->current_action=(uint16_t)action;
    r->started_ms=now;
    r->current_habituation=n;
    r->recent[action]+=(uint16_t)HABITUA_MIN;
    int32_t R=0;
    if(info.sound){
        R=(int32_t)floor_div((int64_t)R_CUSTO_SOM*(3+n),3);
        if(quiet_hours)R+=R_SOM_SILENCIO;
        r->waiting_sound=(medve_reward_wait_sound_t){
            true,(uint16_t)action,now+JANELA_SOM};
    }
    if(requested(action)){
        r->waiting_touch=(medve_reward_wait_touch_t){
            true,(uint16_t)action,now+JANELA_IGNORADO,now,n};
    }
    *intrinsic=R;
    return true;
}
bool medve_snn_reward_event(medve_snn_reward_t *r,
                            medve_reward_event_t event,int64_t now,
                            const int32_t drives[MEDVE_REWARD_DRIVES],
                            medve_reward_result_t *out)
{
    if(!r||!drives||!out||(int)event<0 ||
       (int)event>=MEDVE_EVENT_COUNT||now<0)return false;
    medve_reward_result_t result={0};
    const medve_reward_wait_touch_t pending=r->waiting_touch;
    const bool is_touch=touch_event(event);
    if(is_touch){
        r->waiting_sound.active=false;
        r->waiting_touch.active=false;
    }
    const int64_t dt=now-r->started_ms;
    int32_t reward=0;
    if(event==MEDVE_EVENT_CARINHO){
        reward=dt<=JANELA_CARINHO ? R_CARINHO:0;
    }else if(event==MEDVE_EVENT_COMIDA){
        reward=named(r->current_action,"pedir_comida")?R_COMIDA:0;
    }else {
        const int32_t raw=raw_event_reward(event);
        const int64_t window=event==MEDVE_EVENT_DESLIGOU ?
                             JANELA_DESLIGOU:JANELA_CARINHO;
        if(raw && (unconditional(event) || dt<=window))
            reward=raw;
    }
    if(reward>0){
        int drive=-1;
        switch(event){
        case MEDVE_EVENT_CARINHO: drive=D_AFETO; break;
        case MEDVE_EVENT_COMIDA: drive=D_FOME; break;
        case MEDVE_EVENT_JOGO_FIM:
        case MEDVE_EVENT_JOGO_REPETIU:drive=D_TEDIO;break;
        default: break;
        }
        if(drive>=0)reward=(int32_t)floor_div(
            (int64_t)reward*(100+drives[drive]),100);
        if(reward>0)reward=(int32_t)floor_div(
            (int64_t)reward*3,3+r->current_habituation);
    }
    const bool answered=is_touch && pending.active &&
        called(pending.action) &&
        now-pending.started_ms<=JANELA_RESPOSTA;
    if(answered){
        const int32_t credited=(int32_t)floor_div(
            (int64_t)R_RESPONDEU*3,3+pending.habituation_at_start);
        add(&result,credited,pending.action,event_names[event]);
    }
    if(direct_touch(event) &&
       r->current_action==MEDVE_SNN_ACTION_QUIET && reward==0 &&
       !answered)reward=R_TOQUE_QUIETA;
    if(reward)add(&result,reward,r->current_action,event_names[event]);
    if(result.count){
        r->last_reward=result.items[result.count-1].value;
        r->last_reason=event_names[event];
    }
    *out=result;
    return true;
}
bool medve_snn_reward_tick(medve_snn_reward_t *r,int64_t now,
                           medve_reward_result_t *out)
{
    if(!r||!out||now<0)return false;
    medve_reward_result_t result={0};
    if(r->waiting_sound.active && now>=r->waiting_sound.deadline_ms){
        add(&result,R_SOM_SEM_RESPOSTA,r->waiting_sound.action,
            "som_sem_resposta");
        r->waiting_sound.active=false;
    }
    if(r->waiting_touch.active && now>=r->waiting_touch.deadline_ms){
        add(&result,R_IGNORADO,r->waiting_touch.action,"ignorado");
        r->waiting_touch.active=false;
    }
    if(result.count){
        r->last_reward=result.items[result.count-1].value;
        r->last_reason=result.items[result.count-1].reason;
    }
    *out=result;
    return true;
}
