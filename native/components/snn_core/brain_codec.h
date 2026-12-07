/* Original companion/placa.py brain.bin (CAPB version 1) wire format.
 * Portable C11, little-endian, CRC32; zero heap, zero file/device I/O.
 *
 * Source format has 8 length-prefixed raw arrays in strict order.
 * The view references the input buffer (caller retains ownership).
 * Zero-copy parse does NOT activate the learned SNN or migrate a save.
 * Current source has exactly 100 action neurons. Do NOT silently
 * import a different variant just because its CRC happens to match.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    MEDVE_BRAIN_ACTIONS = 100,
    MEDVE_BRAIN_BLOCK_COUNT = 8,
    MEDVE_BRAIN_HEADER_BYTES = 24,
    MEDVE_BRAIN_WIRE_BYTES = 52402, /* exact original CAPB v1 */
};

typedef enum {
    MEDVE_BRAIN_IH = 0,       /* 107*96 int16 Q4 weights */
    MEDVE_BRAIN_HO = 1,       /* 80*100 int16 learned weights */
    MEDVE_BRAIN_THRESHOLDS = 2, /* 96 int32 */
    MEDVE_BRAIN_CLOCK = 3,    /* 72*100 int16 habit weights */
    MEDVE_BRAIN_DRIVES = 4,   /* 7 int16 */
    MEDVE_BRAIN_REWARD = 5,   /* 100 uint16 */
    MEDVE_BRAIN_TODAY = 6,    /* 100 uint32 */
    MEDVE_BRAIN_YESTERDAY = 7 /* 100 uint32 */
} medve_brain_block_t;

typedef struct {
    uint32_t seed;
    uint32_t age_seconds;
    uint32_t saved_second;
    uint32_t ticks;
    bool sleeping;
    bool affection_ever_60;
} medve_brain_header_t;

typedef struct {
    medve_brain_header_t header;
    const uint8_t *blocks[MEDVE_BRAIN_BLOCK_COUNT];
    uint32_t sizes[MEDVE_BRAIN_BLOCK_COUNT];
} medve_brain_view_t;

size_t medve_brain_expected_block_bytes(medve_brain_block_t block);
uint32_t medve_brain_crc32(const void *buffer, size_t count);

/* On failure *out is NOT modified. Every length and CRC must match.
 * No confidence is placed in an unchecked CAPB header. */
bool medve_brain_decode(const uint8_t *bytes, size_t length,
                        medve_brain_view_t *out);

/* Returns exact encoded length or zero on failure. Does not write any
 * bytes when capacity/view/length checks fail. Block source buffers
 * must not overlap destination. */
size_t medve_brain_encode(const medve_brain_view_t *view,
                          uint8_t *destination, size_t capacity);

/* Portable little-endian accessors for the source's array('h','H','i','I').
 * Reject out-of-range element access without modifying *value. */
bool medve_brain_read_i16(const medve_brain_view_t *view,
                          medve_brain_block_t block, size_t index,
                          int16_t *value);
bool medve_brain_read_i32(const medve_brain_view_t *view,
                          medve_brain_block_t block, size_t index,
                          int32_t *value);
