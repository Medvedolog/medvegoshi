/*
 * Faithful translation of companion/learn.py::Aprendizado.
 * Reuses production snn_kernel.c for original low-level operations.
 * Signed floor division is explicit to match Python for negative R-STDP.
 */
#include "snn_learning.h"
#include <limits.h>
#include <stdint.h>

enum {
    A_MINUS = 3,
    R_SHIFT = 10,
    MARK_K = 1,
    W_MAX = 255,
    TH_MIN = 500,
    TH_MAX = 4000,
    LIMIAR_ALTO = 30,
    LIMIAR_BAIXO = 1,
    LIMIAR_PASSO = 2,
    FORGET_PCT = 1
};

static int64_t floor_div(int64_t a, int64_t b)
{
    const int64_t q = a / b;
    const int64_t r = a % b;
    return q - (r != 0 && ((a < 0) != (b < 0)));
}

static int16_t clip_weight(int64_t value, int16_t floor)
{
    if (value > W_MAX) return W_MAX;
    if (value < floor) return floor;
    return (int16_t)value;
}

bool medve_snn_learning_valid(const medve_snn_learning_t *l)
{
    return l && medve_snn_runtime_validate(l->net) &&
           l->eligibility && l->active_columns && l->weight_ih_birth &&
           l->weight_ho_birth && l->target_sum_h && l->output_floor &&
           l->marked_h && l->marked_actions &&
           l->last_decay_tick >= 0 &&
           l->last_decay_tick <= l->net->tick;
}

bool medve_snn_learning_decay(medve_snn_learning_t *l)
{
    if (!medve_snn_learning_valid(l)) return false;
    const int32_t elapsed = l->net->tick - l->last_decay_tick;
    const int32_t steps = elapsed / MEDVE_SNN_ELIGIBILITY_DECAY_TICKS;
    if (steps <= 0) return true;
    l->last_decay_tick += steps * MEDVE_SNN_ELIGIBILITY_DECAY_TICKS;
    for (size_t action = 0; action < l->net->outputs; ++action) {
        if (l->active_columns[action] &&
            !medve_snn_decair_col(l->eligibility, action,
                                  l->net->outputs, MEDVE_SNN_N_EXC, steps))
            l->active_columns[action] = 0;
    }
    return true;
}

bool medve_snn_learning_step(medve_snn_learning_t *l,
                             const uint16_t *inputs, size_t count)
{
    if (!medve_snn_learning_valid(l) ||
        l->net->tick <= 0 || count > MEDVE_SNN_N_IN ||
        (count && !inputs)) return false;
    for (size_t i = 0; i < count; ++i)
        if (inputs[i] >= MEDVE_SNN_N_IN) return false;

    if (!medve_snn_learning_decay(l)) return false;

    medve_snn_runtime_t *r = l->net;
    const int32_t t = r->tick;
    uint16_t qi[MEDVE_SNN_N_IN];
    uint16_t qx[MEDVE_SNN_N_IN];
    uint16_t trace[MEDVE_SNN_LEARNING_TRACE_COUNT] = {0};

    /* The original Python TRACO: x=255<<8, x-=x>>TRACO_SHIFT. */
    uint32_t x = UINT32_C(255) << 8;
    for (size_t d = 0; d < MEDVE_SNN_TRACE_WINDOW; ++d) {
        trace[d] = (uint16_t)(x >> 8);
        x -= x >> 4;
    }

    /* Post hidden spikes: strengthen active preceding input synapses. */
    if (r->hidden_count) {
        const size_t n = medve_snn_recentes(
            r->last_input, MEDVE_SNN_N_IN, t, 0, trace, qi, qx);
        medve_snn_potenciar(
            r->weights_ih, qi, qx, n,
            r->spikes_h, r->hidden_count, MEDVE_SNN_N_HID);
    }

    /* Input spikes: depress recently active hidden synapses. */
    if (count) {
        const size_t n = medve_snn_recentes(
            r->last_hidden, MEDVE_SNN_N_HID, t, 1, trace, qi, qx);
        if (n)
            medve_snn_deprimir(r->weights_ih, inputs, count, qi,
                               qx, n, MEDVE_SNN_N_HID);
    }

    /* Output spikes: eligibility from recently fired excitatory hidden. */
    if (r->output_count) {
        const size_t n = medve_snn_recentes(
            r->last_hidden, MEDVE_SNN_N_EXC, t, 0, trace, qi, qx);
        for (size_t k = 0; k < r->output_count; ++k) {
            const size_t action = r->spikes_o[k];
            l->active_columns[action] = 1;
            medve_snn_elig_sobe(l->eligibility, qi, qx,
                                 n, action, r->outputs);
        }
    }

    /* Hidden fired AFTER an output: subtract eligibility for active
     * columns, exactly the reverse-timing branch in learn.py. */
    if (r->hidden_count) {
        for (size_t action = 0; action < r->outputs; ++action) {
            if (!l->active_columns[action]) continue;
            const int64_t dt = (int64_t)t - r->last_output[action];
            if (dt <= 0 || dt >= MEDVE_SNN_TRACE_WINDOW) continue;
            const int32_t decrement =
                (A_MINUS * (int32_t)trace[dt]) >> 1;
            for (size_t k = 0; k < r->hidden_count; ++k) {
                const size_t h = r->spikes_h[k];
                if (h < MEDVE_SNN_N_EXC)
                    l->eligibility[h * r->outputs + action] -= decrement;
            }
        }
    }
    return true;
}

bool medve_snn_learning_reward(medve_snn_learning_t *l, size_t action,
                                int32_t reward, int32_t eta)
{
    if (!medve_snn_learning_valid(l) ||
        action >= l->net->outputs || eta < 0 || eta > 100 ||
        reward < -10000 || reward > 10000) return false;
    if (!medve_snn_learning_decay(l)) return false;
    const size_t no = l->net->outputs;
    const int16_t floor = l->output_floor[action];
    for (size_t h = 0; h < MEDVE_SNN_N_EXC; ++h) {
        const size_t k = h * no + action;
        const int32_t e = l->eligibility[k];
        if (e) {
            const int64_t delta = floor_div(
                (int64_t)eta * reward * e, INT64_C(1) << R_SHIFT);
            const int64_t updated = (int64_t)l->net->weights_ho[k] + delta;
            l->net->weights_ho[k] = clip_weight(updated, floor);
        }
    }
    return true;
}

bool medve_snn_learning_mark(medve_snn_learning_t *l, size_t action)
{
    if (!medve_snn_learning_valid(l) || action >= l->net->outputs)
        return false;
    const size_t no = l->net->outputs;
    for (size_t h = 0; h < MEDVE_SNN_N_EXC; ++h) {
        const int64_t dt = (int64_t)l->net->tick - l->net->last_hidden[h];
        l->marked_h[action * MEDVE_SNN_N_EXC + h] =
            dt < MEDVE_SNN_TRACE_WINDOW ? 1 : 0;
    }
    (void)no;
    l->marked_actions[action] = 1;
    return true;
}

bool medve_snn_learning_delayed_reward(medve_snn_learning_t *l,
                                        size_t action, int32_t reward,
                                        int32_t eta)
{
    if (!medve_snn_learning_valid(l) ||
        action >= l->net->outputs || eta < 0 || eta > 100 ||
        reward < -10000 || reward > 10000) return false;
    if (!l->marked_actions[action]) return true;
    const int64_t delta = floor_div(
        (int64_t)eta * reward * MARK_K, 4);
    const int16_t floor = l->output_floor[action];
    const size_t no = l->net->outputs;
    for (size_t h = 0; h < MEDVE_SNN_N_EXC; ++h) {
        if (l->marked_h[action * MEDVE_SNN_N_EXC + h]) {
            const size_t k = h * no + action;
            l->net->weights_ho[k] = clip_weight(
                (int64_t)l->net->weights_ho[k] + delta, floor);
        }
    }
    return true;
}

bool medve_snn_learning_homeostasis(medve_snn_learning_t *l)
{
    if (!medve_snn_learning_valid(l)) return false;
    medve_snn_runtime_t *r = l->net;
    medve_snn_normalizar(r->weights_ih, l->target_sum_h,
                          MEDVE_SNN_N_IN, MEDVE_SNN_N_HID);
    for (size_t h = 0; h < MEDVE_SNN_N_HID; ++h) {
        const int64_t count = r->count_h[h];
        const int64_t threshold = r->threshold_h[h];
        int64_t next = threshold;
        if (count * 100 > LIMIAR_ALTO * MEDVE_SNN_HOMEOSTASIS_TICKS) {
            next += floor_div(threshold * LIMIAR_PASSO, 100);
            if (next > TH_MAX) next = TH_MAX;
        } else if (count * 100 <
                   LIMIAR_BAIXO * MEDVE_SNN_HOMEOSTASIS_TICKS) {
            next -= floor_div(threshold * LIMIAR_PASSO, 100);
            if (next < TH_MIN) next = TH_MIN;
        }
        /* Original C thresholds are within 500..4000 by design. */
        r->threshold_h[h] = (int32_t)next;
        r->count_h[h] = 0;
    }
    return true;
}

static void forget(int16_t *weights, const int16_t *born, size_t count)
{
    for (size_t k = 0; k < count; ++k) {
        const int64_t difference = (int64_t)born[k] - weights[k];
        if (!difference) continue;
        const int64_t abs_diff =
            difference < 0 ? -difference : difference;
        const int64_t step = (abs_diff * FORGET_PCT + 99) / 100;
        weights[k] = (int16_t)(weights[k] +
            (difference > 0 ? step : -step));
    }
}

bool medve_snn_learning_forget(medve_snn_learning_t *l)
{
    if (!medve_snn_learning_valid(l)) return false;
    forget(l->net->weights_ih, l->weight_ih_birth,
           MEDVE_SNN_N_IN * MEDVE_SNN_N_HID);
    forget(l->net->weights_ho, l->weight_ho_birth,
           MEDVE_SNN_N_EXC * l->net->outputs);
    return true;
}
