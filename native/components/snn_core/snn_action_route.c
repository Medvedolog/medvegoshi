#include "snn_action_route.h"
#include "snn_expression.h"
#include <string.h>

static bool eq(const char *text, const char *term)
{
    return text && strcmp(text, term) == 0;
}
static medve_snn_pose_t movement_pose(const char *m)
{
    if (!m) return MEDVE_SNN_POSE_NONE;
    if (eq(m,"olhar")||eq(m,"cavar")||eq(m,"cheirarFlor"))
        return MEDVE_SNN_POSE_CURIOUS;
    if (eq(m,"chegarPerto")) return MEDVE_SNN_POSE_LOVE;
    if (eq(m,"tremer")) return MEDVE_SNN_POSE_AFRAID;
    if (eq(m,"espreguicar")||eq(m,"cochilar")||eq(m,"bocejar"))
        return MEDVE_SNN_POSE_SLEEPY;
    if (eq(m,"susto")||eq(m,"soluco")||eq(m,"tropecar"))
        return MEDVE_SNN_POSE_SURPRISED;
    if (eq(m,"rir")||eq(m,"comemorar")) return MEDVE_SNN_POSE_HAPPY;
    if (eq(m,"tonto")||eq(m,"cambalhota")) return MEDVE_SNN_POSE_DIZZY;
    if (eq(m,"dancar")||eq(m,"girar")) return MEDVE_SNN_POSE_DANCE;
    if (eq(m,"pular")) return MEDVE_SNN_POSE_JUMP;
    if (eq(m,"esconder")) return MEDVE_SNN_POSE_SHY;
    if (eq(m,"chorar")) return MEDVE_SNN_POSE_SAD;
    if (eq(m,"andar")) return MEDVE_SNN_POSE_WALK;
    /* Unknown movement: do not fabricate original animation. */
    return MEDVE_SNN_POSE_NONE;
}
static medve_snn_voice_t sound_voice(const char *sound)
{
    if (eq(sound,"comer")) return MEDVE_SNN_VOICE_NOM;
    if (eq(sound,"feliz")||eq(sound,"festa"))
        return MEDVE_SNN_VOICE_HAPPY;
    if (eq(sound,"triste")) return MEDVE_SNN_VOICE_SAD;
    if (eq(sound,"amor")) return MEDVE_SNN_VOICE_LOVE;
    if (eq(sound,"piu")) return MEDVE_SNN_VOICE_POKE;
    if (eq(sound,"susto")) return MEDVE_SNN_VOICE_OH;
    if (eq(sound,"bocejo")) return MEDVE_SNN_VOICE_YAWN;
    if (eq(sound,"clique")) return MEDVE_SNN_VOICE_TICK;
    /* Original 'moeda' is NOT in native Pip synthesizer: stay silent. */
    return MEDVE_SNN_VOICE_NONE;
}
bool medve_snn_route_build(size_t action,bool allow_audio,
                           medve_snn_route_t *out)
{
    if(!out)return false;
    medve_snn_expression_t source;
    if(!medve_snn_expression_get(action,&source))return false;
    const medve_snn_route_t result={
        .action=(uint16_t)action,
        .pose=movement_pose(source.movement),
        .voice=allow_audio?sound_voice(source.sound):
               MEDVE_SNN_VOICE_NONE,
        .name=source.name,
        .source_movement=source.movement,
        .source_speech=source.speech,
        .source_sound=source.sound,
        .duration_ms=1800
    };
    *out=result;
    return true;
}
void medve_snn_route_gate_init(medve_snn_route_gate_t *gate)
{
    if (!gate) return;
    *gate=(medve_snn_route_gate_t){0};
}
bool medve_snn_route_prepare(medve_snn_route_gate_t *gate,
                             size_t action, int64_t decision_ms,
                             int64_t now_ms, bool lab_running,
                             bool user_clicked, bool allow_audio,
                             medve_snn_route_t *out)
{
    if (!gate||!out||!lab_running||!user_clicked ||
        decision_ms<0||now_ms<decision_ms||
        now_ms-decision_ms>5000 ||
        (gate->has_shown &&
         (decision_ms<=gate->last_decision_ms ||
          now_ms<gate->last_shown_at_ms ||
          now_ms-gate->last_shown_at_ms<1500)))return false;
    if(!medve_snn_route_build(action,allow_audio,out))return false;
    gate->last_decision_ms=decision_ms;
    gate->last_shown_at_ms=now_ms;
    gate->has_shown=true;
    return true;
}
