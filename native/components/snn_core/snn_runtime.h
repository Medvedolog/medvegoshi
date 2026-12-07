/*
 * Original companion/snn.py::Rede.passo() per-tick network runtime.
 * Includes recurrent CSR current with one-tick delay, LIF hidden
 * and output layers, lateral inhibition and noise ring index.
 *
 * The caller owns all buffers. No heap, LVGL, ESP-IDF, NVS or RNG is
 * used by this module; the host/board supplies input spikes, output
 * mask, and the original Python getrandbits(4) noise jitter.
 *
 * The 107x96 matrix and 96-neuron state must be initialized or
 * imported separately. The numeric kernel is already in snn_kernel.c.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_kernel.h"

typedef struct {
    size_t outputs;               /* must be 1..65535 */
    size_t hh_edges;              /* CSR edge count */
    int32_t tick;                 /* original Rede.t */

    int16_t *weights_ih;          /* [107 * 96], Q4 */
    int16_t *weights_ho;          /* [80 * outputs] */
    const uint16_t *hh_rows;      /* [97], CSR row starts */
    const uint16_t *hh_cols;      /* [hh_edges] */
    const int16_t *hh_weights;    /* [hh_edges] */

    int32_t *voltage_h;           /* [96] */
    int32_t *voltage_o;           /* [outputs] */
    uint8_t *refractory_h;        /* [96] */
    uint8_t *refractory_o;        /* [outputs] */
    int32_t *threshold_h;         /* [96], adaptive after homeostasis */
    uint16_t *count_h;            /* [96] */
    uint16_t *count_o;            /* [outputs] */
    int32_t *last_input;          /* [107] */
    int32_t *last_hidden;         /* [96] */
    int32_t *last_output;         /* [outputs] */
    int16_t *direct;              /* [outputs], updated by Cerebro */

    int16_t *noise;               /* [1024], adult-noise regeneration */
    int32_t *current_h;           /* [96] scratch, as Rede._I */
    int32_t *current_o;           /* [outputs] scratch, as Rede._J */
    uint16_t *spikes_h;           /* [96] previous then current, _bh */
    uint16_t *spikes_o;           /* [outputs] previous then current, _bo */
    uint8_t *prior_output_mask;   /* [outputs], as Rede._ant */

    size_t hidden_count;          /* previous/current spk_h count */
    size_t output_count;          /* previous/current spk_o count */
    size_t noise_index;           /* Rede._rk (modulo 1024) */
} medve_snn_runtime_t;

/* Safe structural check; intended to run at setup and on each untrusted
 * imported snapshot. Caller must still provide correctly-sized buffers. */
bool medve_snn_runtime_validate(const medve_snn_runtime_t *net);

/* True on success. False on invalid input/CSR/spike/index with no
 * changes to any state; jitter must be in [0,15].
 * Input spikes may be empty (count=0, input=NULL).
 * Outputs are in net->spikes_h/o with net->hidden/output_count.
 */
bool medve_snn_runtime_step(medve_snn_runtime_t *net,
                            const uint16_t *input, size_t input_count,
                            const uint8_t *output_mask, uint8_t jitter);
