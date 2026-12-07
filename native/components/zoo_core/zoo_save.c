/* MGZ1 version 1 (56 bytes, all multibyte fields little-endian):
 * 0 magic[4], 4 version, 5 flags, 6 waste, 7 reserved zero,
 * 8 actor[12] (literal stable ID, zero-padded), 20 four binary64 stats:
 * satiety, happiness, energy, health, then 52 CRC32(bytes 0..51).
 * No raw structs, enum ordinals, timestamps or platform storage.
 */
#include "zoo_save.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <string.h>

_Static_assert(CHAR_BIT==8 && sizeof(double)==8 && FLT_RADIX==2 &&
               DBL_MANT_DIG==53 && DBL_MAX_EXP==1024,
               "MGZ1 requires IEEE-754 binary64 and 8-bit bytes");

enum { ACTOR_AT=8, ACTOR_BYTES=12, STATS_AT=20, CRC_AT=52 };
enum { SICK=1, ASLEEP=2, NAP=4 };

bool medve_zoo_save_actor_supported(const char *id)
{
    /* Wire identity and NVS key never depend on menu order. */
    static const char *const actors[]={
        "capi","elefante","pato","polvo","calopsita","cachorro",
        "gato","et","sapinho","girafa","bjorni","fennec"
    };
    if (!id) return false;
    for (size_t i=0;i<sizeof actors/sizeof actors[0];++i)
        if (!strcmp(id,actors[i])) return true;
    return false;
}

static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t crc=UINT32_C(0xffffffff);
    for (size_t i=0;i<n;++i) {
        crc ^= p[i];
        for (unsigned j=0;j<8;++j)
            crc=(crc>>1) ^ ((crc&1u) ? UINT32_C(0xedb88320) : 0u);
    }
    return ~crc;
}

static void write_le(uint8_t *p, unsigned n, uint64_t value)
{
    for (unsigned i=0;i<n;++i) p[i]=(uint8_t)(value>>(i*8));
}

static uint64_t read_le(const uint8_t *p, unsigned n)
{
    uint64_t v=0;
    for (unsigned i=0;i<n;++i) v|=(uint64_t)p[i]<<(i*8);
    return v;
}

static bool stat_valid(double v)
{
    return isfinite(v) && v>=0.0 && v<=100.0;
}

static bool valid(const medve_zoo_care_t *s)
{
    return s->waste<=3 && (!s->nap || s->asleep) && stat_valid(s->satiety) &&
           stat_valid(s->happiness) && stat_valid(s->energy) && stat_valid(s->health);
}

size_t medve_zoo_save_encode(const char *id, const medve_zoo_care_t *s,
                            uint8_t *out, size_t capacity)
{
    if (!s || !out || capacity<MEDVE_ZOO_CARE_WIRE_BYTES ||
        !medve_zoo_save_actor_supported(id) || !valid(s)) return 0;

    uint8_t buffer[MEDVE_ZOO_CARE_WIRE_BYTES]={0};
    memcpy(buffer,"MGZ1",4);
    buffer[4]=1;
    buffer[5]=(uint8_t)((s->sick ? SICK : 0) | (s->asleep ? ASLEEP : 0) |
                        (s->nap ? NAP : 0));
    buffer[6]=s->waste;
    memcpy(buffer+ACTOR_AT,id,strlen(id)); /* whitelist: at most nine bytes */
    const double stats[]={s->satiety,s->happiness,s->energy,s->health};
    for (unsigned i=0;i<4;++i) {
        uint64_t bits;
        memcpy(&bits,&stats[i],sizeof bits);
        write_le(buffer+STATS_AT+i*8,8,bits);
    }
    write_le(buffer+CRC_AT,4,crc32(buffer,CRC_AT));
    memcpy(out,buffer,sizeof buffer);
    return sizeof buffer;
}

bool medve_zoo_save_decode(const char *id, const uint8_t *bytes,
                           size_t length, medve_zoo_care_t *s)
{
    if (!s || !bytes || length!=MEDVE_ZOO_CARE_WIRE_BYTES ||
        !medve_zoo_save_actor_supported(id) || memcmp(bytes,"MGZ1",4) ||
        bytes[4]!=1 || (bytes[5]&~(SICK|ASLEEP|NAP)) || bytes[7]!=0 ||
        read_le(bytes+CRC_AT,4)!=crc32(bytes,CRC_AT)) return false;

    uint8_t actor[ACTOR_BYTES]={0};
    memcpy(actor,id,strlen(id));
    if (memcmp(bytes+ACTOR_AT,actor,sizeof actor)) return false;

    double stats[4];
    for (unsigned i=0;i<4;++i) {
        const uint64_t bits=read_le(bytes+STATS_AT+i*8,8);
        memcpy(&stats[i],&bits,sizeof bits);
    }
    const medve_zoo_care_t record={
        .satiety=stats[0],.happiness=stats[1],.energy=stats[2],.health=stats[3],
        .waste=bytes[6],.sick=(bytes[5]&SICK)!=0,.asleep=(bytes[5]&ASLEEP)!=0,
        .nap=(bytes[5]&NAP)!=0,
    };
    if (!valid(&record)) return false;
    *s=record;
    return true;
}

