/* MedveGoshi Native Pip portable snapshot codec, version 1.
 * Explicit little-endian fields: never serializes compiler struct padding.
 * Pure C11; no filesystem, NVS, SPIFFS, or MicroPython dependencies.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "pet.h"

#define PIP_SAVE_WIRE_VERSION 1u
#define PIP_SAVE_HEADER_BYTES 16u
#define PIP_SAVE_MAX_BYTES 256u

/* Reports exact bytes needed, or zero when state/schema invalid. */
size_t pip_save_encode(const pet_t *state, uint8_t *dst, size_t capacity);
/* Decode transactionally: an error never modifies *state. */
bool pip_save_decode(const uint8_t *src, size_t size, pet_t *state);
/* Deterministic IEEE CRC32 over byte array; useful for host tests. */
uint32_t pip_save_crc32(const void *src, size_t count);
