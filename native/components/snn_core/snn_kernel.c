/*
 * Exact arithmetic port of companion/nucleo.py (10 kernels).
 * The host differential suite executes each Python reference routine
 * against this C file for repeated seeded input/state vectors.
 *
 * In C, signed >> and / on negatives do not have Python's universally
 * specified floor semantics. Explicit arithmetic below avoids the
 * otherwise architecture/compiler-dependent negative-learning drift.
 */
#include "snn_kernel.h"
#include <stdint.h>

enum {
    SH_H = 6,                /* I_SCALE(2) + W_FRAC(4) */
    TAU = 4,
    V_REST = 0,
    V_RESET = -200,
    V_TH = 1000,
    REFRAC = 2,
    I_OUT_MUL = 6,
    LATERAL = 80,
    A_PLUS = 2,
    A_MINUS = 3,
    STDP_SHIFT = 14,
    WM = 255 << 4,
    ELIG_MUL = 7,
    ELIG_SHIFT = 5,
};

static int64_t floor_div(int64_t numerator, int64_t denominator)
{
    /* denominator is nonzero at all callsites. C truncates towards zero;
       CPython floors; correct only when signs differ and remainder exists. */
    const int64_t quotient = numerator / denominator;
    const int64_t remainder = numerator % denominator;
    return quotient - (remainder != 0 &&
                       ((numerator < 0) != (denominator < 0)));
}

static int64_t signed_shift(int64_t value, unsigned shift)
{
    return floor_div(value, (int64_t)UINT64_C(1) << shift);
}

void medve_snn_soma_ih(int32_t *current, const int16_t *weights,
                       const uint16_t *spikes, size_t count, size_t hidden)
{
    for (size_t h = 0; h < hidden; ++h) current[h] = 0;
    for (size_t k = 0; k < count; ++k) {
        size_t base = (size_t)spikes[k] * hidden;
        for (size_t h = 0; h < hidden; ++h)
            current[h] += weights[base + h];
    }
}

size_t medve_snn_oculta(const int32_t *current, int32_t *voltage,
                        uint8_t *refractory, const int32_t *threshold,
                        uint16_t *spike_count, int32_t *last_spike,
                        const int16_t *noise_table, uint16_t *out,
                        size_t noise_index, int32_t tick, size_t hidden)
{
    size_t n = 0;
    for (size_t h = 0; h < hidden; ++h) {
        if (refractory[h]) {
            --refractory[h];
            continue;
        }
        int64_t vv = voltage[h];
        vv += signed_shift(current[h], SH_H) -
              signed_shift(vv - V_REST, TAU) +
              noise_table[(noise_index + h) & 1023u];
        if (vv >= threshold[h]) {
            vv = V_RESET;
            refractory[h] = REFRAC;
            ++spike_count[h];
            last_spike[h] = tick;
            out[n++] = (uint16_t)h;
        }
        voltage[h] = (int32_t)vv;
    }
    return n;
}

void medve_snn_soma_ho(int32_t *current, const int16_t *weights,
                       const uint16_t *spikes, size_t count,
                       size_t outputs, size_t excitatory)
{
    for (size_t o = 0; o < outputs; ++o) current[o] = 0;
    for (size_t k = 0; k < count; ++k) {
        const size_t h = spikes[k];
        if (h < excitatory) {
            const size_t base = h * outputs;
            for (size_t o = 0; o < outputs; ++o)
                current[o] += weights[base + o];
        }
    }
}

size_t medve_snn_saida(const int32_t *current, int32_t *voltage,
                       uint8_t *refractory, int32_t *last_spike,
                       uint16_t *spike_count, const int16_t *direct,
                       const uint8_t *mask, const int16_t *noise_table,
                       const uint8_t *prior, uint16_t *out,
                       size_t noise_index, int32_t tick, int32_t lateral,
                       size_t outputs)
{
    size_t n = 0;
    for (size_t o = 0; o < outputs; ++o) {
        if (!mask[o]) {
            voltage[o] = V_REST;
            continue;
        }
        if (refractory[o]) {
            --refractory[o];
            continue;
        }
        const int32_t inhibition = lateral - (prior[o] ? LATERAL : 0);
        int64_t vv = voltage[o];
        vv += (int64_t)current[o] * I_OUT_MUL +
              direct[o] - inhibition -
              signed_shift(vv - V_REST, TAU) +
              noise_table[(noise_index + o) & 1023u];
        if (vv >= V_TH) {
            vv = V_RESET;
            refractory[o] = REFRAC;
            last_spike[o] = tick;
            ++spike_count[o];
            out[n++] = (uint16_t)o;
        }
        voltage[o] = (int32_t)vv;
    }
    return n;
}

void medve_snn_potenciar(int16_t *weights, const uint16_t *pre,
                         const uint16_t *trace, size_t n_pre,
                         const uint16_t *post, size_t n_post, size_t hidden)
{
    for (size_t j = 0; j < n_post; ++j) {
        const size_t h = post[j];
        for (size_t q = 0; q < n_pre; ++q) {
            const size_t pos = (size_t)pre[q] * hidden + h;
            const int64_t delta = signed_shift(
                (int64_t)A_PLUS * trace[q] * (WM - weights[pos]),
                STDP_SHIFT);
            weights[pos] = (int16_t)(weights[pos] + delta);
        }
    }
}

void medve_snn_deprimir(int16_t *weights, const uint16_t *pre,
                        size_t n_pre, const uint16_t *post,
                        const uint16_t *trace, size_t n_post, size_t hidden)
{
    for (size_t k = 0; k < n_pre; ++k) {
        const size_t base = (size_t)pre[k] * hidden;
        for (size_t q = 0; q < n_post; ++q) {
            const size_t pos = base + post[q];
            const int64_t delta = signed_shift(
                (int64_t)A_MINUS * trace[q] * weights[pos],
                STDP_SHIFT);
            weights[pos] = (int16_t)(weights[pos] - delta);
        }
    }
}

void medve_snn_normalizar(int16_t *weights, const int32_t *target,
                          size_t inputs, size_t hidden)
{
    for (size_t h = 0; h < hidden; ++h) {
        int64_t sum = 0;
        for (size_t i = 0; i < inputs; ++i)
            sum += weights[i * hidden + h];
        if (sum) {
            for (size_t i = 0; i < inputs; ++i) {
                size_t pos = i * hidden + h;
                const int64_t v = floor_div(
                    (int64_t)weights[pos] * target[h], sum);
                weights[pos] = (int16_t)(v > WM ? WM : v);
            }
        }
    }
}

size_t medve_snn_recentes(const int32_t *last_spike, size_t count,
                          int32_t tick, int32_t minimum,
                          const uint16_t *trace, uint16_t *indices,
                          uint16_t *traces)
{
    size_t found = 0;
    for (size_t i = 0; i < count; ++i) {
        const int64_t elapsed = (int64_t)tick - last_spike[i];
        if (elapsed >= minimum && elapsed < MEDVE_SNN_TRACE_WINDOW) {
            indices[found] = (uint16_t)i;
            traces[found++] = trace[elapsed];
        }
    }
    return found;
}

void medve_snn_elig_sobe(int32_t *eligibility, const uint16_t *indices,
                         const uint16_t *traces, size_t count,
                         size_t action, size_t outputs)
{
    for (size_t q = 0; q < count; ++q) {
        const size_t pos = (size_t)indices[q] * outputs + action;
        eligibility[pos] += (int32_t)((A_PLUS * traces[q]) >> 1);
    }
}

int medve_snn_decair_col(int32_t *eligibility, size_t action,
                         size_t outputs, size_t excitatory,
                         int32_t elapsed_steps)
{
    int alive = 0;
    for (size_t h = 0; h < excitatory; ++h) {
        const size_t pos = h * outputs + action;
        int64_t value = eligibility[pos];
        if (value) {
            if (elapsed_steps > 20) {
                value = 0;
            } else {
                for (int32_t step = 0; step < elapsed_steps; ++step) {
                    value -= signed_shift(value * ELIG_MUL, ELIG_SHIFT);
                    if (value > -8 && value < 8) {
                        value = 0;
                        break;
                    }
                }
            }
            eligibility[pos] = (int32_t)value;
            if (value) alive = 1;
        }
    }
    return alive;
}
