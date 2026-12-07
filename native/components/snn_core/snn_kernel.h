/*
 * Portable C11 implementation of the ten hot loops in companion/nucleo.py.
 * Exact integer semantics for valid network-sized values, including Python
 * floor division and right-shifts of negative signed integers.
 *
 * THIS IS NOT THE COMPLETE COMPANION SNN: no encoder, network scheduler,
 * R-STDP policy, action selection, or saved learning state is activated.
 * Only caller-supplied buffers are touched: no heap, timers, I/O or globals.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

enum {
    MEDVE_SNN_N_IN = 107,
    MEDVE_SNN_N_HID = 96,
    MEDVE_SNN_N_EXC = 80,
    MEDVE_SNN_TICK_MS = 50,
    MEDVE_SNN_TRACE_WINDOW = 16,
};

/* Caller owns all buffers. Element sizes mirror Python arrays:
   array('i') => int32, array('h') => int16, array('H') => uint16,
   array('B') => uint8. Indices must be within caller-supplied dimensions.
   Outputs and weights must remain in their on-device numeric range.
 */
void medve_snn_soma_ih(int32_t *current, const int16_t *weights,
                       const uint16_t *spikes, size_t count, size_t hidden);
size_t medve_snn_oculta(const int32_t *current, int32_t *voltage,
                        uint8_t *refractory, const int32_t *threshold,
                        uint16_t *spike_count, int32_t *last_spike,
                        const int16_t *noise_table, uint16_t *out,
                        size_t noise_index, int32_t tick, size_t hidden);
void medve_snn_soma_ho(int32_t *current, const int16_t *weights,
                       const uint16_t *spikes, size_t count,
                       size_t outputs, size_t excitatory);
size_t medve_snn_saida(const int32_t *current, int32_t *voltage,
                       uint8_t *refractory, int32_t *last_spike,
                       uint16_t *spike_count, const int16_t *direct,
                       const uint8_t *mask, const int16_t *noise_table,
                       const uint8_t *prior, uint16_t *out,
                       size_t noise_index, int32_t tick, int32_t lateral,
                       size_t outputs);
void medve_snn_potenciar(int16_t *weights, const uint16_t *pre,
                         const uint16_t *trace, size_t n_pre,
                         const uint16_t *post, size_t n_post, size_t hidden);
void medve_snn_deprimir(int16_t *weights, const uint16_t *pre,
                        size_t n_pre, const uint16_t *post,
                        const uint16_t *trace, size_t n_post, size_t hidden);
void medve_snn_normalizar(int16_t *weights, const int32_t *target,
                          size_t inputs, size_t hidden);
size_t medve_snn_recentes(const int32_t *last_spike, size_t count,
                          int32_t tick, int32_t minimum,
                          const uint16_t *trace, uint16_t *indices,
                          uint16_t *traces);
void medve_snn_elig_sobe(int32_t *eligibility, const uint16_t *indices,
                         const uint16_t *traces, size_t count,
                         size_t action, size_t outputs);
int medve_snn_decair_col(int32_t *eligibility, size_t action,
                         size_t outputs, size_t excitatory,
                         int32_t elapsed_steps);
