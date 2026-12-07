/* N3F3: one-shot explicitly authorized neural action PREVIEW.
 * Converts original expression metadata into native pet cue categories.
 *
 * The source expressions are compiled from companion/expressao.py.
 * Pip and Ryska are NOT the original Vida animation engine; mapped
 * poses are documented native visual approximations, never presented
 * as a faithful port of original movement code.
 *
 * Standalone C11: no ESP-IDF, LVGL, sound, filesystem or pet model.
 * Calling this function does not execute a movement or enqueue audio.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    MEDVE_SNN_POSE_NONE,
    MEDVE_SNN_POSE_CURIOUS,
    MEDVE_SNN_POSE_LOVE,
    MEDVE_SNN_POSE_AFRAID,
    MEDVE_SNN_POSE_SLEEPY,
    MEDVE_SNN_POSE_SURPRISED,
    MEDVE_SNN_POSE_HAPPY,
    MEDVE_SNN_POSE_DIZZY,
    MEDVE_SNN_POSE_DANCE,
    MEDVE_SNN_POSE_JUMP,
    MEDVE_SNN_POSE_SHY,
    MEDVE_SNN_POSE_SAD,
    MEDVE_SNN_POSE_WALK
} medve_snn_pose_t;

typedef enum {
    MEDVE_SNN_VOICE_NONE,
    MEDVE_SNN_VOICE_POKE,
    MEDVE_SNN_VOICE_HAPPY,
    MEDVE_SNN_VOICE_SAD,
    MEDVE_SNN_VOICE_OH,
    MEDVE_SNN_VOICE_LOVE,
    MEDVE_SNN_VOICE_NOM,
    MEDVE_SNN_VOICE_YAWN,
    MEDVE_SNN_VOICE_TICK
} medve_snn_voice_t;

typedef struct {
    uint16_t action;
    medve_snn_pose_t pose;
    medve_snn_voice_t voice;   /* NONE unless separate audio consent */
    const char *name;          /* immutable original action ID */
    const char *source_movement; /* nullable original movement */
    const char *source_speech;   /* nullable original Russian phrase */
    const char *source_sound;    /* nullable original sound ID */
    uint16_t duration_ms;       /* time-limited visual preview ONLY */
} medve_snn_route_t;

typedef struct {
    int64_t last_shown_at_ms;
    int64_t last_decision_ms;
    bool has_shown;
} medve_snn_route_gate_t;

/* Build a source-based visual cue only; never authorizes rendering or
 * sound. The manual and experimental auto gates are independent. */
bool medve_snn_route_build(size_t action,bool allow_audio,
                           medve_snn_route_t *out);
void medve_snn_route_gate_init(medve_snn_route_gate_t *gate);

/* User consent MUST come from a direct LVGL button interaction.
 * Result must be from the last 5s, cannot be replayed and is limited
 * to 1 visual preview per 1500ms. A paused/failed LAB cannot route.
 * allow_audio is a separate manual request, not the mere availability
 * of CONFIG_MEDVE_NATIVE_PIP_AUDIO; no speaker work occurs in C.
 *
 * All rejection paths leave gate and *out unchanged.
 */
bool medve_snn_route_prepare(medve_snn_route_gate_t *gate,
                             size_t action, int64_t decision_ms,
                             int64_t now_ms, bool lab_running,
                             bool user_clicked, bool allow_audio,
                             medve_snn_route_t *out);
