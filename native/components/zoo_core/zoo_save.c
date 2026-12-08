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


/* MGZ2: checked MGZ1 prefix (version/magic changed), then age minutes f64,
 * adult days u8, departure u8, two reserved bytes and outer CRC32.
 * The former interior CRC checks the care prefix as version 1. */
size_t medve_zoo_resident_encode(const char *id, const medve_zoo_care_t *care,
                               const medve_zoo_life_t *life, uint8_t *out, size_t capacity)
{
    uint8_t wire[MEDVE_ZOO_RESIDENT_WIRE_BYTES]={0};
    if (!out || capacity<sizeof wire ||
        medve_zoo_life_stage(life)==MEDVE_ZOO_LIFE_INVALID ||
        !medve_zoo_save_encode(id,care,wire,sizeof wire)) return 0;
    wire[3]='2';
    wire[4]=2;
    uint64_t bits;
    memcpy(&bits,&life->age_minutes,sizeof bits);
    write_le(wire+56,8,bits);
    wire[64]=(uint8_t)life->adult_days;
    wire[65]=life->departed?1:0;
    write_le(wire+68,4,crc32(wire,68));
    memcpy(out,wire,sizeof wire);
    return sizeof wire;
}

bool medve_zoo_resident_decode(const char *id, const uint8_t *bytes,size_t n,
                              medve_zoo_care_t *care, medve_zoo_life_t *life)
{
    if (!care || !life || !bytes) return false;
    medve_zoo_care_t c;
    medve_zoo_life_t l={.age_minutes=4*1440,.adult_days=24};
    if (n==MEDVE_ZOO_CARE_WIRE_BYTES) {
        if (!medve_zoo_save_decode(id,bytes,n,&c)) return false;
    } else {
        if (n!=MEDVE_ZOO_RESIDENT_WIRE_BYTES || memcmp(bytes,"MGZ2",4) ||
            bytes[4]!=2 || bytes[65]>1 || bytes[66] || bytes[67] ||
            read_le(bytes+68,4)!=crc32(bytes,68)) return false;
        uint8_t prefix[MEDVE_ZOO_CARE_WIRE_BYTES];
        memcpy(prefix,bytes,sizeof prefix);
        prefix[3]='1';
        prefix[4]=1;
        if (!medve_zoo_save_decode(id,prefix,sizeof prefix,&c)) return false;
        const uint64_t bits=read_le(bytes+56,8);
        memcpy(&l.age_minutes,&bits,sizeof bits);
        l.adult_days=bytes[64];
        l.departed=bytes[65]!=0;
        if (medve_zoo_life_stage(&l)==MEDVE_ZOO_LIFE_INVALID) return false;
    }
    *care=c;
    *life=l;
    return true;
}

size_t medve_zoo_timed_encode(const char *id, const medve_zoo_care_t *care,
    const medve_zoo_life_t *life, uint64_t epoch, uint8_t *out, size_t capacity)
{
    uint8_t record[MEDVE_ZOO_TIMED_WIRE_BYTES];
    if (!out || capacity<sizeof record ||
        !medve_zoo_resident_encode(id,care,life,record,sizeof record)) return 0;
    record[3]='3';
    record[4]=3;
    write_le(record+68,8,epoch);
    write_le(record+76,4,crc32(record,76));
    memcpy(out,record,sizeof record);
    return sizeof record;
}

bool medve_zoo_timed_decode(const char *id, const uint8_t *bytes,size_t n,
    medve_zoo_care_t *care, medve_zoo_life_t *life, uint64_t *epoch)
{
    if (!bytes || !epoch) return false;
    if (n!=MEDVE_ZOO_TIMED_WIRE_BYTES) {
        if (!medve_zoo_resident_decode(id,bytes,n,care,life)) return false;
        *epoch=0;
        return true;
    }
    if (memcmp(bytes,"MGZ3",4) || bytes[4]!=3 ||
        read_le(bytes+76,4)!=crc32(bytes,76)) return false;
    uint8_t record[MEDVE_ZOO_RESIDENT_WIRE_BYTES];
    memcpy(record,bytes,68);
    record[3]='2';
    record[4]=2;
    write_le(record+68,4,crc32(record,68));
    if (!medve_zoo_resident_decode(id,record,MEDVE_ZOO_RESIDENT_WIRE_BYTES,care,life))
        return false;
    *epoch=read_le(bytes+68,8);
    return true;
}
