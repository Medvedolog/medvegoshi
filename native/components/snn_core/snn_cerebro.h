/* Companion/cerebro.py::Cerebro — single-second native coordinator.
 *
 * It connects original C modules without allocating memory or accessing
 * GPIO/RTC/Flash/LVGL. All network matrices, buffers, encoder and learned
 * weights must be already initialized and owned by the caller.
 *
 * Hardware activation is deliberately absent. A safe per-pet allocator,
 * brain migration, and real hardware sensors/action adapters are next.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_actions.h"
#include "snn_clock.h"
#include "snn_drives.h"
#include "snn_encoder.h"
#include "snn_learning.h"
#include "snn_reward.h"
#include "snn_runtime.h"

enum { MEDVE_CEREBRO_TICKS_PER_SECOND=20, MEDVE_CEREBRO_EVENTS=8 };
typedef struct {
    medve_snn_senses_t senses;
    /* Extra source context keys not handled by the neural encoder. */
    int32_t food, voice, wifi, outside, pattern, afs;
    int32_t other_energy, touched, dna_new;
} medve_snn_sample_t;

typedef struct {
    /* Exactly one byte of getrandbits(8), then getrandbits(4) per tick.
       Noise callback emulates the original random.randint(-amp,amp)
       when the affection-dependent noise amplitude changes. */
    uint8_t (*get_bits)(void *user, unsigned bits);
    int16_t (*get_noise)(void *user, int32_t amplitude);
    void *user;
} medve_snn_random_t;

typedef struct {
    medve_snn_runtime_t *net;    /* already initialized 100-action Rede */
    medve_snn_learning_t *learn;
    medve_snn_encoder_t *encoder;
    medve_snn_clock_t *clock;
    medve_snn_drives_t drives;
    medve_snn_action_state_t actions;
    medve_snn_reward_t rewards;
    uint8_t mask[MEDVE_SNN_ACTIONS];
    uint16_t action_minute[MEDVE_SNN_ACTIONS];
    uint32_t today[MEDVE_SNN_ACTIONS], yesterday[MEDVE_SNN_ACTIONS];
    int64_t event_ms[MEDVE_CEREBRO_EVENTS];
    uint32_t age_seconds;
    uint32_t executed_neural_ticks;
    int64_t last_second_ms;
    int32_t minute;
    int32_t pending_response; /* -1 none, 0 positive, 2 punishment */
    uint16_t last_action;
    uint16_t action_sleep, action_wake, action_lie;
    uint16_t request_food, request_affection, hide_face;
    int16_t noise_amplitude;
    bool strong_stimulus;
    bool ready;
} medve_snn_cerebro_t;

/* Requires valid 100-action source matrices, CSR, learning and clock.
 * Does not initialize or import neural weights and does not change saves. */
bool medve_snn_cerebro_init(medve_snn_cerebro_t *c,
                            medve_snn_runtime_t *net,
                            medve_snn_learning_t *learning,
                            medve_snn_encoder_t *encoder,
                            medve_snn_clock_t *clock);
/* Apply owner/world event. Source event ordering: reward calculated
 * from OLD needs, then neural+time learning, finally update needs. */
bool medve_snn_cerebro_event(medve_snn_cerebro_t *c,
                             medve_reward_event_t event,
                             int64_t now_ms);
/* One complete source-second: needs, expiry, sleep/lock, 20 50ms
 * encoder+SNN+STDP ticks, selection, execution, sound cost/reward.
 * Caller must supply the original chronological reading and RNG.
 * The output index is 0..99. No action hardware effects are fired. */
bool medve_snn_cerebro_second(medve_snn_cerebro_t *c,
                              const medve_snn_sample_t *sample,
                              int64_t now_ms,
                              const medve_snn_random_t *random,
                              uint16_t *output_action);


/* Optional real-game restrictions; original host parity uses the unchanged
 * entrypoint above. allowed is an array of exactly 100 entries. */
typedef struct {
    const uint8_t *allowed;
    bool clock_known; /* genuine local minute, not a cosmetic day/night theme */
} medve_snn_game_policy_t;
bool medve_snn_cerebro_game_second(medve_snn_cerebro_t *c,
    const medve_snn_sample_t *sample,int64_t now_ms,const medve_snn_random_t *random,
    uint16_t *output_action,const medve_snn_game_policy_t *policy);
