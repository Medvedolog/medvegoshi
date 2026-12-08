/* First portable Zoo Vida slice: directed walking and yawn-to-sleep.
 * Port of vida.py; no renderer, automatic idle actions, hardware or saves. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MEDVE_VIDA_NONE, MEDVE_VIDA_WALK, MEDVE_VIDA_YAWN, MEDVE_VIDA_SLEEP
} medve_vida_move_t;

typedef enum {
    MEDVE_VIDA_EYES_NORMAL, MEDVE_VIDA_EYES_SLEEPY, MEDVE_VIDA_EYES_CLOSED
} medve_vida_eyes_t;

typedef enum {
    MEDVE_VIDA_MOUTH_O, MEDVE_VIDA_MOUTH_OPEN, MEDVE_VIDA_MOUTH_HALF, MEDVE_VIDA_MOUTH_SMILE
} medve_vida_mouth_t;

enum {
    MEDVE_VIDA_POSE_FLIP = 1u << 0, MEDVE_VIDA_POSE_DY = 1u << 1,
    MEDVE_VIDA_POSE_EYES = 1u << 2, MEDVE_VIDA_POSE_MOUTH = 1u << 3,
    MEDVE_VIDA_POSE_SX = 1u << 4, MEDVE_VIDA_POSE_SY = 1u << 5,
    MEDVE_VIDA_POSE_FX = 1u << 6, MEDVE_VIDA_POSE_MS = 1u << 7
};

typedef struct {
    /* Uniform [0, 1) and uniform {0, 1}, respectively. RNG state is caller-owned.
     * Each may be NULL if the chosen state transition does not use it. */
    double (*unit)(void *ctx);
    unsigned (*sleep_choice)(void *ctx);
    void *ctx;
} medve_vida_random_t;

typedef struct {
    double x;
    double next_idle_ms;
    double duration_ms, walk_from_x, walk_to_x;
    int64_t last_ms, move_at_ms, awake_until_ms, say_at_ms, say_until_ms;
    medve_vida_move_t move, last_move;
    uint8_t recent_sleep[8], recent_count;
    const char *say; /* static UTF-8 literal or NULL */
    bool ready, asleep, going_sleep;
} medve_vida_state_t;

typedef struct {
    double x, dy, sx, sy;
    int64_t elapsed_ms;
    unsigned fields; /* the sparse fields emitted by vida.passo()['lp'] */
    medve_vida_move_t move; /* may still be WALK/YAWN on the final rendered frame */
    medve_vida_eyes_t eyes;
    medve_vida_mouth_t mouth;
    int flip;
    bool tear, asleep;
    const char *say; /* static UTF-8 literal or NULL */
} medve_vida_frame_t;

/* A single monotonic nonnegative ms clock; repeating the same ms is allowed.
 * Valid x is 0..240; stage/output remain unchanged on invalid input.
 * The caller owns initialized state and must not edit it between API calls.
 * A caller RNG draw already made cannot be rolled back. */
bool medve_vida_init(medve_vida_state_t *state, int64_t now_ms, double x);
/* Equivalent to tocar(..., 'andar') with no auto dialogue. */
bool medve_vida_walk_start(medve_vida_state_t *state, int64_t now_ms,
                          bool slow, const medve_vida_random_t *random);
/* Explicit motion replay uses a supplied target and duration. It does not
 * record a lastMove, matching the raw move used by the Python golden. */
bool medve_vida_walk_replay(medve_vida_state_t *state, int64_t now_ms,
                           double target_x, double duration_ms);
/* Touch drag interrupts movement and places the pet without saving a position. */
bool medve_vida_place(medve_vida_state_t *state,int64_t now_ms,double x);
/* Equivalent to acordar(...), with source's default 60-second awake grace. */
bool medve_vida_wake(medve_vida_state_t *state, int64_t now_ms);
/* An explicit owner bedtime overrides wake grace; existing movement ends normally. */
bool medve_vida_allow_sleep(medve_vida_state_t *state, int64_t now_ms);
/* On reopening an already asleep pet, start from sleep rather than replay yawn. */
bool medve_vida_restore_sleep(medve_vida_state_t *state, int64_t now_ms);
bool medve_vida_step(medve_vida_state_t *state, int64_t now_ms, bool sleep_due,
                     const medve_vida_random_t *random,
                     medve_vida_frame_t *frame);

