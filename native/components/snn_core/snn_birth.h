/* An original SOURCE-GENERATED network's immutable birth state.
 *
 * CAPB brain.bin saves only learned weights, thresholds and habits.
 * The original Python Rede(seed) ALSO generates recurrent CSR edges,
 * initial synapses and initial noise table. Those cannot be reconstructed
 * safely from a CAPB record alone by merely seeding a C PRNG.
 *
 * MBI1 is a separate, build-host-generated birth blueprint from the
 * REAL companion/snn.py::Rede. It is not a user save and must never
 * replace brain.bin or brain.bak. All lengths are strictly bounded;
 * data slices borrow the original memory until the caller copies them.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_kernel.h"

enum {
    MEDVE_SNN_BIRTH_HEADER_BYTES = 32,
    MEDVE_SNN_BIRTH_MAX_EDGES = MEDVE_SNN_N_HID *
                                 (MEDVE_SNN_N_HID - 1),
    MEDVE_SNN_BIRTH_ACTIONS = 100
};

typedef struct {
    uint32_t seed;
    size_t edges;
    const uint8_t *birth_ih;  /* 107*96 signed little-endian 16 */
    const uint8_t *birth_ho;  /* 80*100 signed little-endian 16 */
    const uint8_t *csr_rows;  /* 97 unsigned little-endian 16 */
    const uint8_t *csr_cols;  /* edges unsigned little-endian 16 */
    const uint8_t *csr_weights; /* edges signed little-endian 16 */
    const uint8_t *noise;     /* 1024 signed little-endian 16 */
} medve_snn_birth_view_t;

size_t medve_snn_birth_expected_bytes(size_t edges);
uint16_t medve_snn_birth_u16(const uint8_t *src);
int16_t medve_snn_birth_i16(const uint8_t *src);
/* CRC32, version, original model dimensions and CSR topology.
 * Writes *out only after the entire blueprint validates. */
bool medve_snn_birth_decode(const uint8_t *bytes, size_t length,
                            medve_snn_birth_view_t *out);
