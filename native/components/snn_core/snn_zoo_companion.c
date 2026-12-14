#include "snn_zoo_companion.h"
#include "snn_expression.h"
#include <string.h>

typedef struct {
    const char *action;
    medve_companion_motion_t motion;
    const char *fallback, *label_ru;
} binding_t;

/* Each allowed decision has an implemented local effect or is deliberately
 * quiet. Source implementations requiring sensors, other pets, audio or
 * mini-games are not executable here. */
static const binding_t bindings[]={
    {"ficar_quieta",MEDVE_COMP_NONE,NULL,"Тихо"},
    {"dormir",MEDVE_COMP_SLEEP,NULL,"Спит"},{"acordar",MEDVE_COMP_WAKE,"Просыпаюсь!","Просыпается"},
    {"comer",MEDVE_COMP_EAT,NULL,"Ест"},{"pedir_comida",MEDVE_COMP_APPROACH,"Хочу есть","Просит еды"},
    {"sorrir",MEDVE_COMP_LAUGH,NULL,"Улыбается"},{"sorriso_largo",MEDVE_COMP_PARTY,NULL,"Широко улыбается"},
    {"piscar",MEDVE_COMP_SCAN,NULL,"Моргает"},{"olhar_de_lado",MEDVE_COMP_SCAN,NULL,"Косится"},
    {"surpresa",MEDVE_COMP_STARTLE,NULL,"Удивляется"},{"cara_de_tedio",MEDVE_COMP_SAD,NULL,"Скучает"},
    {"lagrimazinha",MEDVE_COMP_SAD,NULL,"Плачет"},{"esconder_rosto",MEDVE_COMP_SAD,NULL,"Прячет мордочку"},
    {"pedir_carinho",MEDVE_COMP_APPROACH,"Погладь меня","Просит ласки"},
    {"pedir_brincar",MEDVE_COMP_JUMP,"Поиграем?","Хочет играть"},
    {"chamar_atencao_silenciosa",MEDVE_COMP_APPROACH,"Я здесь","Зовёт"},
    {"mostrar_curiosidade",MEDVE_COMP_LOOK,"Ой, что это?","Любопытничает"},
    {"pedir_abraco",MEDVE_COMP_APPROACH,"Обнимемся?","Просит обнять"},
    {"agradecer",MEDVE_COMP_PARTY,"Спасибо!","Благодарит"},
    {"olhar_em_volta",MEDVE_COMP_SCAN,NULL,"Оглядывается"},
    {"farejar",MEDVE_COMP_LOOK,NULL,"Нюхает"},
    {"mudar_de_canto",MEDVE_COMP_WALK,NULL,"Меняет место"},
    {"espiar",MEDVE_COMP_APPROACH,NULL,"Подглядывает"},
    {"dancinha",MEDVE_COMP_DANCE,NULL,"Танцует"},{"balancar",MEDVE_COMP_DANCE,NULL,"Качается"},
    {"girar",MEDVE_COMP_SPIN,NULL,"Кружится"},{"fazer_charme",MEDVE_COMP_SPIN,"Я милашка?","Красуется"},
    {"pular",MEDVE_COMP_JUMP,NULL,"Прыгает"},{"tremer",MEDVE_COMP_TREMBLE,NULL,"Дрожит"},
    {"elogiar_dono",MEDVE_COMP_PARTY,"Ты лучший!","Хвалит хозяина"},{"bravinha",MEDVE_COMP_TREMBLE,"Р-р-р!","Сердится"},
};

static const binding_t *binding(unsigned action)
{
    medve_snn_action_info_t info;
    if (!medve_snn_action_info(action,&info)) return NULL;
    for (size_t i=0;i<sizeof bindings/sizeof bindings[0];++i)
        if (!strcmp(bindings[i].action,info.name)) return &bindings[i];
    return NULL;
}

bool medve_companion_init(medve_companion_t *s,medve_snn_cerebro_t *brain,int64_t now)
{
    if (!s || !brain || !brain->ready || now<0) return false;
    *s=(medve_companion_t){.brain=brain,.last_second=-1,.last_touch=now,
                           .last_event=-1,.touch_region=-1,.touch_type=-1};
    for (unsigned i=0;i<MEDVE_SNN_ACTIONS;++i) s->allowed[i]=binding(i)!=NULL;
    return s->allowed[brain->action_sleep] && s->allowed[brain->action_wake];
}

bool medve_companion_carry(medve_companion_t *s,int64_t now)
{
    if (!s || !s->brain || now<s->last_event || now<s->last_second ||
        now<0 || now>=INT64_MAX-60000) return false;
    /* Source Ponte.evento('colo'): body/held encoder cue only,
     * without changing recent-touch counters, rewards or drives. */
    s->last_event=now;
    s->touch_region=0;
    s->touch_type=2;
    return true;
}
bool medve_companion_event(medve_companion_t *s,medve_reward_event_t event,int64_t now)
{
    if (!s || !s->brain || now<s->last_event || now<s->last_second ||
        now<0 || now>=INT64_MAX-60000) return false;
    if (event!=MEDVE_EVENT_CARINHO && event!=MEDVE_EVENT_TOQUE &&
        event!=MEDVE_EVENT_ESTRELA && event!=MEDVE_EVENT_COMIDA &&
        event!=MEDVE_EVENT_JOGO_FIM && event!=MEDVE_EVENT_SHH) return false;
    if (!medve_snn_cerebro_event(s->brain,event,now)) return false;
    s->last_event=now;
    if (event==MEDVE_EVENT_JOGO_FIM) return true;
    if (event==MEDVE_EVENT_COMIDA) s->food_until=now+60000;
    s->last_touch=now;
    s->touches[s->touch_next]=now;
    s->touch_next=(s->touch_next+1)%32;
    if (s->touch_count<32) ++s->touch_count;
    if (event!=MEDVE_EVENT_COMIDA) {
        s->touch_type=(event==MEDVE_EVENT_ESTRELA || event==MEDVE_EVENT_SHH) ? 1 : 0;
        s->touch_region=(event==MEDVE_EVENT_TOQUE || event==MEDVE_EVENT_SHH) ? 1 : 0;
    }
    return true;
}

bool medve_companion_step(medve_companion_t *s,int64_t now,int32_t minute,bool weekend,
                         bool night,const medve_snn_random_t *rng,medve_companion_cue_t *cue)
{
    if (!s || !s->brain || !cue || now<=0 || now%1000 || now<=s->last_second ||
        now<s->last_event || now<s->last_touch || minute<-1 || minute>=1440) return false;
    int count=0;
    for (unsigned i=0;i<s->touch_count;++i) count+=now-s->touches[i]<60000;
    int64_t idle=(now-s->last_touch)/1000;
    medve_snn_sample_t sample={0};
    sample.senses=(medve_snn_senses_t){
        .minute=minute<0?0:minute, .weekend=weekend, .night=night,
        .touch_region=s->touch_region, .touch_type=s->touch_type,
        .touches_60s=count,.seconds_no_touch=(int32_t)(idle>86400?86400:idle),
        .movement=-1,.sound_event=-1,.weather=-1,.response=-1,
    };
    sample.food=now<s->food_until;
    const medve_snn_game_policy_t policy={.allowed=s->allowed,.clock_known=minute>=0};
    const int64_t before=s->brain->actions.last_started[s->brain->actions.current];
    const uint16_t old=s->brain->actions.current;
    uint16_t action;
    if (!medve_snn_cerebro_game_second(s->brain,&sample,now,rng,&action,&policy)) return false;
    s->last_second=now;
    s->touch_type=s->touch_region=-1;
    const binding_t *b=binding(action);
    if (!b) return false;
    medve_snn_expression_t ex;
    if (!medve_snn_expression_get(action,&ex)) return false;
    const bool started=old!=action || before!=s->brain->actions.last_started[action];
    const char *speech=ex.speech && ex.speech[0]!='@' ? ex.speech : b->fallback;
    *cue=(medve_companion_cue_t){.action=action,.motion=b->motion,.speech=speech,.started=started,.label_ru=b->label_ru};
    return true;
}
