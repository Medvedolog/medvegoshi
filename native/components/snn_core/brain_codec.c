/* Exact original companion/placa.py: CAPB <4sHIIIIBB, eight LE
 * u32 length-prefixed byte blocks, LE u32 zlib/binascii CRC32.
 * No unaligned type-puns or host byte-order assumptions.
 */
#include "brain_codec.h"
#include <string.h>

static const uint32_t section_sizes[MEDVE_BRAIN_BLOCK_COUNT] = {
    107u * 96u * 2u, 80u * 100u * 2u, 96u * 4u,
    72u * 100u * 2u, 7u * 2u, 100u * 2u,
    100u * 4u, 100u * 4u,
};
_Static_assert(24u + 8u * 4u +
               107u*96u*2u + 80u*100u*2u + 96u*4u +
               72u*100u*2u + 7u*2u + 100u*2u +
               100u*4u + 100u*4u + 4u ==
               (int)MEDVE_BRAIN_WIRE_BYTES,
               "CAPB v1 format dimensions changed");

static uint16_t load16(const uint8_t *x)
{
    return (uint16_t)x[0] | ((uint16_t)x[1] << 8);
}
static uint32_t load32(const uint8_t *x)
{
    return (uint32_t)x[0] | ((uint32_t)x[1] << 8) |
           ((uint32_t)x[2] << 16) | ((uint32_t)x[3] << 24);
}
static void put16(uint8_t *x, uint16_t v)
{
    x[0] = (uint8_t)v;
    x[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *x, uint32_t v)
{
    x[0] = (uint8_t)v;
    x[1] = (uint8_t)(v >> 8);
    x[2] = (uint8_t)(v >> 16);
    x[3] = (uint8_t)(v >> 24);
}
size_t medve_brain_expected_block_bytes(medve_brain_block_t block)
{
    if ((int)block < 0 || (int)block >= MEDVE_BRAIN_BLOCK_COUNT)
        return 0;
    return section_sizes[block];
}

uint32_t medve_brain_crc32(const void *buffer, size_t count)
{
    if (!buffer && count) return 0;
    const uint8_t *data = (const uint8_t *)buffer;
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < count; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k)
            crc = (crc >> 1) ^
                  ((crc & 1u) ? UINT32_C(0xedb88320) : 0u);
    }
    return ~crc;
}

bool medve_brain_decode(const uint8_t *bytes, size_t length,
                        medve_brain_view_t *out)
{
    if (!bytes || !out || length != MEDVE_BRAIN_WIRE_BYTES ||
        memcmp(bytes, "CAPB", 4) != 0 || load16(bytes+4) != 1 ||
        bytes[22] > 1 || bytes[23] > 1 ||
        load32(bytes + length - 4) !=
            medve_brain_crc32(bytes, length - 4)) return false;

    medve_brain_view_t candidate = {0};
    candidate.header.seed = load32(bytes + 6);
    candidate.header.age_seconds = load32(bytes + 10);
    candidate.header.saved_second = load32(bytes + 14);
    candidate.header.ticks = load32(bytes + 18);
    candidate.header.sleeping = bytes[22] != 0;
    candidate.header.affection_ever_60 = bytes[23] != 0;

    size_t off = MEDVE_BRAIN_HEADER_BYTES;
    for (size_t k = 0; k < MEDVE_BRAIN_BLOCK_COUNT; ++k) {
        if (off > length - 8 ||
            load32(bytes + off) != section_sizes[k]) return false;
        candidate.sizes[k] = section_sizes[k];
        candidate.blocks[k] = bytes + off + 4;
        off += 4 + section_sizes[k];
        if (off > length - 4) return false;
    }
    if (off != length - 4) return false;
    *out = candidate;
    return true;
}

size_t medve_brain_encode(const medve_brain_view_t *view,
                          uint8_t *dest, size_t capacity)
{
    if (!view || !dest || capacity < MEDVE_BRAIN_WIRE_BYTES)
        return 0;
    for (int k = 0; k < MEDVE_BRAIN_BLOCK_COUNT; ++k)
        if (!view->blocks[k] || view->sizes[k] != section_sizes[k])
            return 0;

    memcpy(dest, "CAPB", 4);
    put16(dest + 4, 1);
    put32(dest + 6, view->header.seed);
    put32(dest + 10, view->header.age_seconds);
    put32(dest + 14, view->header.saved_second);
    put32(dest + 18, view->header.ticks);
    dest[22] = view->header.sleeping ? 1 : 0;
    dest[23] = view->header.affection_ever_60 ? 1 : 0;
    size_t off = MEDVE_BRAIN_HEADER_BYTES;
    for (int k = 0; k < MEDVE_BRAIN_BLOCK_COUNT; ++k) {
        put32(dest + off, section_sizes[k]);
        off += 4;
        memcpy(dest + off, view->blocks[k], section_sizes[k]);
        off += section_sizes[k];
    }
    put32(dest + off, medve_brain_crc32(dest, off));
    return off + 4;
}

static size_t block_stride(medve_brain_block_t block)
{
    if ((int)block < 0 || (int)block >= MEDVE_BRAIN_BLOCK_COUNT)
        return 0;
    return block == MEDVE_BRAIN_THRESHOLDS ||
           block == MEDVE_BRAIN_TODAY ||
           block == MEDVE_BRAIN_YESTERDAY ? 4u : 2u;
}

bool medve_brain_read_i16(const medve_brain_view_t *view,
                          medve_brain_block_t block, size_t index,
                          int16_t *value)
{
    if (!view || !value || block_stride(block) != 2u ||
        !view->blocks[block] ||
        view->sizes[block] != section_sizes[block] ||
        index >= section_sizes[block] / 2u) return false;
    const uint16_t number = load16(view->blocks[block] + index * 2u);
    *value = number <= INT16_MAX ? (int16_t)number :
             (int16_t)((int32_t)number - 65536);
    return true;
}

bool medve_brain_read_i32(const medve_brain_view_t *view,
                          medve_brain_block_t block, size_t index,
                          int32_t *value)
{
    if (!view || !value || block_stride(block) != 4u ||
        !view->blocks[block] ||
        view->sizes[block] != section_sizes[block] ||
        index >= section_sizes[block] / 4u) return false;
    const uint32_t number = load32(view->blocks[block] + index * 4u);
    *value = number <= INT32_MAX ? (int32_t)number :
             (int32_t)((int64_t)number - INT64_C(4294967296));
    return true;
}
