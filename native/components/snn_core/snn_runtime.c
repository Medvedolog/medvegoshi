/* Exact tick order from companion/snn.py::Rede.passo().
 * External owner controls the original network initialization,
 * input encoder, getrandbits(4) and learning. This module NEVER
 * reads/writes flash and is not activated on the game screen yet.
 */
#include "snn_runtime.h"
#include <limits.h>
#include <string.h>

bool medve_snn_runtime_validate(const medve_snn_runtime_t *n)
{
    if (!n || !n->outputs || n->outputs > UINT16_MAX ||
        n->hh_edges > UINT16_MAX || n->tick < 0 ||
        n->hidden_count > MEDVE_SNN_N_HID ||
        n->output_count > n->outputs || n->noise_index >= 1024 ||
        !n->weights_ih || !n->weights_ho || !n->hh_rows ||
        !n->hh_cols || !n->hh_weights || !n->voltage_h ||
        !n->voltage_o || !n->refractory_h || !n->refractory_o ||
        !n->threshold_h || !n->count_h || !n->count_o ||
        !n->last_input || !n->last_hidden || !n->last_output ||
        !n->direct || !n->noise || !n->current_h || !n->current_o ||
        !n->spikes_h || !n->spikes_o || !n->prior_output_mask)
        return false;

    if (n->hh_rows[0] != 0 ||
        n->hh_rows[MEDVE_SNN_N_HID] != n->hh_edges) return false;

    for (size_t h = 0; h < MEDVE_SNN_N_HID; ++h) {
        if (n->hh_rows[h] > n->hh_rows[h + 1] ||
            n->hh_rows[h + 1] > n->hh_edges) return false;
    }
    for (size_t k = 0; k < n->hh_edges; ++k)
        if (n->hh_cols[k] >= MEDVE_SNN_N_HID) return false;
    for (size_t k = 0; k < n->hidden_count; ++k)
        if (n->spikes_h[k] >= MEDVE_SNN_N_HID) return false;
    for (size_t k = 0; k < n->output_count; ++k)
        if (n->spikes_o[k] >= n->outputs) return false;
    return true;
}

bool medve_snn_runtime_step(medve_snn_runtime_t *n,
                            const uint16_t *input, size_t input_count,
                            const uint8_t *mask, uint8_t jitter)
{
    if (!medve_snn_runtime_validate(n) ||
        (input_count && !input) || !mask ||
        input_count > MEDVE_SNN_N_IN || jitter > 15 ||
        n->tick == INT32_MAX)
        return false;

    /* Validate before the first state mutation (fail closed). */
    for (size_t k = 0; k < input_count; ++k)
        if (input[k] >= MEDVE_SNN_N_IN) return false;

    const int32_t tick = n->tick + 1;
    for (size_t k = 0; k < input_count; ++k)
        n->last_input[input[k]] = tick;

    medve_snn_soma_ih(n->current_h, n->weights_ih,
                      input, input_count, MEDVE_SNN_N_HID);

    /* Each previous hidden spike contributes one tick LATER.
       Python uses whh[k] << W_FRAC; multiplying by 16 is defined
       C even when the inhibitory weight is negative. */
    for (size_t k = 0; k < n->hidden_count; ++k) {
        const size_t h = n->spikes_h[k];
        for (size_t e = n->hh_rows[h]; e < n->hh_rows[h + 1]; ++e)
            n->current_h[n->hh_cols[e]] +=
                (int32_t)n->hh_weights[e] * 16;
    }

    const size_t rk = n->noise_index + jitter;
    const size_t hidden = medve_snn_oculta(
        n->current_h, n->voltage_h, n->refractory_h,
        n->threshold_h, n->count_h, n->last_hidden,
        n->noise, n->spikes_h, rk, tick, MEDVE_SNN_N_HID);

    medve_snn_soma_ho(n->current_o, n->weights_ho,
                      n->spikes_h, hidden, n->outputs,
                      MEDVE_SNN_N_EXC);

    /* Keep PREVIOUS output indices before overwriting spikes_o.
       This matches self.spk_o and self._ant in the Python runtime. */
    const size_t previous_outputs = n->output_count;
    const int32_t lateral = (int32_t)(80 * previous_outputs);
    for (size_t k = 0; k < previous_outputs; ++k)
        n->prior_output_mask[n->spikes_o[k]] = 1;

    const size_t outputs = medve_snn_saida(
        n->current_o, n->voltage_o, n->refractory_o,
        n->last_output, n->count_o, n->direct, mask,
        n->noise, n->prior_output_mask, n->spikes_o,
        rk + MEDVE_SNN_N_HID, tick, lateral, n->outputs);

    /* Original Python resets only marked entries. A clean mask is an
       invariant of a valid initialized runtime. */
    memset(n->prior_output_mask, 0, n->outputs);

    n->tick = tick;
    n->hidden_count = hidden;
    n->output_count = outputs;
    n->noise_index = (rk + MEDVE_SNN_N_HID) & 1023u;
    return true;
}
