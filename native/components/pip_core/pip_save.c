/*
 * Portable field-by-field Pip state serialization, no raw pet_t copies.
 * MGP1 header (16B): magic[4], wire_version u16, PET_VERSION u16,
 * payload_length u32, CRC32(payload) u32. All integers little endian;
 * float fields are IEEE-754 binary32 little endian.
 *
 * Decoder validates header, CRC, exact size, field ranges, and temporal
 * invariants before changing the caller's state. No storage I/O here.
 */
#include "pip_save.h"
#include "moods.h"
#include <math.h>
#include <string.h>
#include <limits.h>

_Static_assert(sizeof(float) == 4, "Requires IEEE-754 f32 width");
_Static_assert(sizeof(int64_t) == 8, "Requires int64_t width");
_Static_assert(CHAR_BIT == 8, "Requires 8-bit bytes");

typedef struct {
    uint8_t *ptr;
    size_t left;
    bool ok;
} writer_t;

typedef struct {
    const uint8_t *ptr;
    size_t left;
    bool ok;
} reader_t;

static void put(writer_t *w, uint64_t value, size_t count)
{
    if (!w->ok || w->left < count) { w->ok = false; return; }
    for (size_t i = 0; i < count; ++i) {
        w->ptr[i] = (uint8_t)(value >> (i * 8));
    }
    w->ptr += count;
    w->left -= count;
}

static uint64_t get(reader_t *r, size_t count)
{
    if (!r->ok || r->left < count) { r->ok = false; return 0; }
    uint64_t result = 0;
    for (size_t i = 0; i < count; ++i) {
        result |= (uint64_t)r->ptr[i] << (8 * i);
    }
    r->ptr += count;
    r->left -= count;
    return result;
}

static uint32_t bits_float(float f)
{
    uint32_t v = 0;
    memcpy(&v, &f, 4);
    return v;
}

static float float_bits(uint32_t v)
{
    float f = 0;
    memcpy(&f, &v, 4);
    return f;
}

uint32_t pip_save_crc32(const void *src, size_t count)
{
    const uint8_t *bytes = src;
    uint32_t crc = UINT32_C(0xffffffff);
    for (size_t i = 0; i < count; ++i) {
        crc ^= bytes[i];
        for (int j = 0; j < 8; ++j) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1);
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & mask);
        }
    }
    return ~crc;
}

static bool in(float n, float lo, float hi)
{
    return isfinite(n) && n >= lo && n <= hi;
}

static bool mood_or_unset(int n)
{
    return n == -1 || (n >= 0 && n < PIP_MOOD_COUNT);
}

static bool valid(const pet_t *p)
{
    const int64_t cap = INT64_C(4102444800); /* 2100-01-01 UTC */
    if (p->version != PET_VERSION || p->last < 0 || p->last > cap ||
        p->up_until < 0 || p->up_until > cap + 86400 ||
        p->after_until < 0 || p->after_until > cap + 86400 ||
        p->rare_at < 0 || p->rare_at > cap + 86400 ||
        p->hold_since < 0 || p->hold_since > p->last ||
        p->charge_since < 0 || p->charge_since > p->last ||
        p->woke_at < 0 || p->woke_at > p->last ||
        p->stuffed_at < 0 || p->stuffed_at > p->last) return false;
    if (!in(p->food, 0, 1) || !in(p->energy, 0, 1) ||
        !in(p->fun, 0, 1) || !in(p->love, 0, 1) ||
        !in(p->walk, 0, 1) || !in(p->day_mood, -1, 1) ||
        !in(p->day_base, -1, 1) || !in(p->stride, 0, 100) ||
        !isfinite(p->annoy) || p->annoy < 0 ||
        !isfinite(p->unseen) || p->unseen < 0) return false;
    if (p->day < 0 || p->day > cap / 86400 + 1 ||
        p->slot < 0 || p->slot > cap / 300 + 1 ||
        p->steps_today < 0 || p->rng == 0 ||
        (p->bedded && !p->asleep) ||
        p->bat < -1 || p->bat > 100 ||
        !mood_or_unset(p->after_mood) ||
        p->after_why < 0 || p->after_why > PET_AFTER_FED_UP ||
        (p->rare_mood != -1 && p->rare_mood != PIP_STONED &&
         p->rare_mood != PIP_PINKEYE) ||
        p->pool < -1 || p->pool > 3 ||
        p->hold < -1 || p->hold > PET_WHY_URGE * 16 + 15 ||
        !mood_or_unset(p->cur) || !mood_or_unset(p->prev))
        return false;
    return true;
}

/* Explicit, ordered wire schema; order must remain immutable for v1.
 * 32-bit signed fields encoded as two's-complement low bits.
 */
#define W_U32(field) put(w, p->field, 4)
#define W_I32(field) put(w, (uint32_t)p->field, 4)
#define W_I64(field) put(w, (uint64_t)p->field, 8)
#define W_F32(field) put(w, bits_float(p->field), 4)
#define W_I8(field)  put(w, (uint8_t)p->field, 1)
#define W_BOOL(field) put(w, p->field ? 1u : 0u, 1)
static void write_state(writer_t *w, const pet_t *p)
{
    W_U32(version);
    W_I64(last); W_I64(up_until);
    W_F32(food); W_F32(energy); W_F32(fun); W_F32(love); W_F32(walk);
    W_F32(day_mood); W_F32(annoy);
    W_I32(day); W_I32(steps_today); W_U32(rng);
    W_BOOL(asleep); W_BOOL(bedded); W_BOOL(charging);
    W_I8(bat); W_I8(after_mood); W_I8(after_why); W_I8(rare_mood);
    W_I8(pool); W_I8(hold); W_I8(cur); W_I8(prev);
    W_I32(slot);
    W_F32(day_base); W_F32(stride); W_F32(unseen);
    W_I64(after_until); W_I64(rare_at); W_I64(hold_since);
    W_I64(charge_since); W_I64(woke_at); W_I64(stuffed_at);
}
#undef W_U32
#undef W_I32
#undef W_I64
#undef W_F32
#undef W_I8
#undef W_BOOL

/* Avoid out-of-range signed conversions on wire decoding. */
static int32_t signed32(uint32_t bits)
{
    int32_t value = 0;
    memcpy(&value, &bits, sizeof(value));
    return value;
}
static int64_t signed64(uint64_t bits)
{
    int64_t value = 0;
    memcpy(&value, &bits, sizeof(value));
    return value;
}
#define R_U32(field) (p->field = (uint32_t)get(r, 4))
#define R_I32(field) (p->field = signed32((uint32_t)get(r, 4)))
#define R_I64(field) (p->field = signed64(get(r, 8)))
#define R_F32(field) (p->field = float_bits((uint32_t)get(r, 4)))
#define R_I8(field)  (p->field = (int8_t)(uint8_t)get(r, 1))
#define R_BOOL(field) do { uint64_t v = get(r, 1); if (v > 1) r->ok = false; p->field = v != 0; } while (0)
static void read_state(reader_t *r, pet_t *p)
{
    R_U32(version);
    R_I64(last); R_I64(up_until);
    R_F32(food); R_F32(energy); R_F32(fun); R_F32(love); R_F32(walk);
    R_F32(day_mood); R_F32(annoy);
    R_I32(day); R_I32(steps_today); R_U32(rng);
    R_BOOL(asleep); R_BOOL(bedded); R_BOOL(charging);
    R_I8(bat); R_I8(after_mood); R_I8(after_why); R_I8(rare_mood);
    R_I8(pool); R_I8(hold); R_I8(cur); R_I8(prev);
    R_I32(slot);
    R_F32(day_base); R_F32(stride); R_F32(unseen);
    R_I64(after_until); R_I64(rare_at); R_I64(hold_since);
    R_I64(charge_since); R_I64(woke_at); R_I64(stuffed_at);
}
#undef R_U32
#undef R_I32
#undef R_I64
#undef R_F32
#undef R_I8
#undef R_BOOL

enum { PAYLOAD_BYTES =
    4 + 8 + 8 +
    7 * 4 +  /* food..annoy */
    3 * 4 +  /* day, steps, rng */
    3 + 8 + /* booleans and signed single bytes */
    4 +     /* slot */
    3 * 4 + /* day_base, stride, unseen */
    6 * 8   /* time markers */
};
_Static_assert(PAYLOAD_BYTES + PIP_SAVE_HEADER_BYTES <= PIP_SAVE_MAX_BYTES,
               "Pip save must fit fixed bounded buffer");

size_t pip_save_encode(const pet_t *p, uint8_t *dst, size_t capacity)
{
    if (!p || !dst || !valid(p) ||
        capacity < PIP_SAVE_HEADER_BYTES + PAYLOAD_BYTES) return 0;
    writer_t w = {dst + PIP_SAVE_HEADER_BYTES, PAYLOAD_BYTES, true};
    write_state(&w, p);
    if (!w.ok || w.left != 0) return 0;
    uint8_t *h = dst;
    memcpy(h, "MGP1", 4);
    h[4] = PIP_SAVE_WIRE_VERSION; h[5] = 0;
    h[6] = PET_VERSION; h[7] = 0;
    uint32_t len = PAYLOAD_BYTES;
    uint32_t crc = pip_save_crc32(dst + PIP_SAVE_HEADER_BYTES, PAYLOAD_BYTES);
    for (int j = 0; j < 4; ++j) {
        h[8 + j] = (uint8_t)(len >> (8 * j));
        h[12 + j] = (uint8_t)(crc >> (8 * j));
    }
    return PIP_SAVE_HEADER_BYTES + PAYLOAD_BYTES;
}

bool pip_save_decode(const uint8_t *src, size_t size, pet_t *p)
{
    if (!src || !p || size != PIP_SAVE_HEADER_BYTES + PAYLOAD_BYTES ||
        memcmp(src, "MGP1", 4) != 0 ||
        src[4] != PIP_SAVE_WIRE_VERSION || src[5] != 0 ||
        src[6] != PET_VERSION || src[7] != 0) return false;
    reader_t h = {src + 8, 8, true};
    uint32_t len = (uint32_t)get(&h, 4);
    uint32_t expected_crc = (uint32_t)get(&h, 4);
    if (!h.ok || len != PAYLOAD_BYTES ||
        pip_save_crc32(src + PIP_SAVE_HEADER_BYTES, PAYLOAD_BYTES) != expected_crc)
        return false;
    pet_t candidate = {0};
    reader_t payload = {src + PIP_SAVE_HEADER_BYTES, PAYLOAD_BYTES, true};
    read_state(&payload, &candidate);
    if (!payload.ok || payload.left != 0 || !valid(&candidate)) return false;
    *p = candidate;
    return true;
}
