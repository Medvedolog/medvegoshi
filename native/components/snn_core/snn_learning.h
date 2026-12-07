/*
 * Original companion/learn.py::Aprendizado learning policy in portable C11.
 * STDP, reward-modulated eligibility (R-STDP), delayed marks, homeostasis,
 * daily forgetting. The caller owns ALL memory; no NVS or allocation.
 *
 * Not enabled in gameplay until safe per-pet brain checkpoint/migration,
 * full Cerebro orchestration and a physical ESP32-S3 performance test.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_runtime.h"

enum {
    MEDVE_SNN_LEARNING_TRACE_COUNT = MEDVE_SNN_TRACE_WINDOW + 1,
    MEDVE_SNN_ELIGIBILITY_DECAY_TICKS = 16,
    MEDVE_SNN_HOMEOSTASIS_TICKS = 100
};

typedef struct {
    medve_snn_runtime_t *net;
    int32_t *eligibility;            /* [80 * outputs], input initialized zero */
    uint8_t *active_columns;        /* [outputs], input initialized zero */
    const int16_t *weight_ih_birth; /* [107 * 96], original Rede.w_ih0 */
    const int16_t *weight_ho_birth; /* [80 * outputs], original Rede.w_ho0 */
    const int32_t *target_sum_h;    /* [96], original Rede.soma_h */
    const int16_t *output_floor;    /* [outputs], original pisos */
    uint8_t *marked_h;              /* [outputs * 80], per-action recent spikes */
    uint8_t *marked_actions;        /* [outputs], mark presence */
    int32_t last_decay_tick;        /* Aprendizado.t_decai, initially 0 */
} medve_snn_learning_t;

/* Verify presence of buffers and runtime CSR, not buffer capacity.
 * Valid weights, times and memory sizes are the calling owner's contract.
 */
bool medve_snn_learning_valid(const medve_snn_learning_t *l);

/* Called immediately after medve_snn_runtime_step() for same input spikes.
 * Original learn.passo: decay -> input STDP -> output eligibility ->
 * post-output anti-correlation. Requires current r.t > 0.
 */
bool medve_snn_learning_step(medve_snn_learning_t *l,
                             const uint16_t *inputs, size_t count);

/* The original per-action eligibility decay (ticks/16 floor). */
bool medve_snn_learning_decay(medve_snn_learning_t *l);

/* Original Aprendizado.recompensa(R, acao, eta), includes decay first. */
bool medve_snn_learning_reward(medve_snn_learning_t *l, size_t action,
                                int32_t reward, int32_t eta);

/* Original Aprendizado.marcar(acao) and recompensa_atrasada(...). */
bool medve_snn_learning_mark(medve_snn_learning_t *l, size_t action);
bool medve_snn_learning_delayed_reward(medve_snn_learning_t *l, size_t action,
                                        int32_t reward, int32_t eta);

/* Original homeostase(), esquecer(). Call at the original 100-tick
 * and day boundaries in the future full Cerebro coordinator. */
bool medve_snn_learning_homeostasis(medve_snn_learning_t *l);
bool medve_snn_learning_forget(medve_snn_learning_t *l);
