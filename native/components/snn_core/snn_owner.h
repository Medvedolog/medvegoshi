/* A complete original Companion neural state in ONE bounded allocation.
 *
 * The owner makes source-accurate birth weights/CSR/noise live in RAM,
 * creates the 100-action C network, learning, encoder, clock, and Cerebro
 * coordinator, and supports optionally restoring the original CAPB file.
 *
 * The allocator is INJECTED: ESP-IDF must pass SPIRAM|8BIT allocator,
 * host tests pass malloc. No implicit Flash I/O or startup behavior.
 * Do not activate from Pip/Ryska until real sensor/animation adapters
 * and asynchronous task isolation are validated on physical hardware.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "snn_birth.h"
#include "snn_cerebro.h"
#include "brain_codec.h"

typedef struct medve_snn_owner medve_snn_owner_t;
typedef void *(*medve_snn_alloc_fn)(size_t bytes, void *user);
typedef void (*medve_snn_free_fn)(void *pointer, void *user);

size_t medve_snn_owner_bytes_for_edges(size_t edges);
medve_snn_owner_t *medve_snn_owner_create(
    const uint8_t *birth_blueprint, size_t birth_bytes,
    medve_snn_alloc_fn allocate, medve_snn_free_fn release,
    void *user);
void medve_snn_owner_destroy(medve_snn_owner_t *owner);
uint32_t medve_snn_owner_seed(const medve_snn_owner_t *owner);
size_t medve_snn_owner_used_bytes(const medve_snn_owner_t *owner);

/* Expose the portable C controller only after validated provisioning.
 * No scheduler or game screen calls this yet. */
medve_snn_cerebro_t *medve_snn_owner_cerebro(medve_snn_owner_t *owner);

/* Initial CAPB restore, matching companion/placa.py::_ler(): rebuild
 * Rede(seed) first, then overlay the 8 learned fields. Refuses the
 * wrong seed, invalid CRC/length, or restoration of a running network.
 * IMPORTANT: Python CPython and MicroPython may have DIFFERENT RNG
 * algorithms. A matching seed and a valid CAPB CRC do NOT prove that
 * a source-generated birth topology matches the original saved brain.
 * Caller must explicitly attest that this exact MBI1 topology was
 * generated using the SAME source/runtime as the original saved brain.
 * This gate is always FALSE by default at the future UI/integration.
 * Failure leaves the full state unchanged. */
bool medve_snn_owner_restore(medve_snn_owner_t *owner,
                             const uint8_t *brain_bin,size_t brain_bytes,
                             bool same_birth_topology_verified);

/* Encode current learned state in exactly the original CAPB v1 format.
 * This only returns bytes to caller; NO direct filesystem writes.
 * Caller must explicitly authorize, verify fresh layout and
 * save via the already implemented brain_store layer. */
size_t medve_snn_owner_snapshot(const medve_snn_owner_t *owner,
                                 uint32_t saved_second,
                                 uint8_t *destination,size_t capacity);
