/* MBI1 little-endian source-birth blueprint verifier.
 * The encoder is the build-host Python tool, NOT an ESP32 RNG imitation.
 */
#include "snn_birth.h"
#include "brain_codec.h"
#include <limits.h>
#include <string.h>

uint16_t medve_snn_birth_u16(const uint8_t *src)
{
    return (uint16_t)src[0] | ((uint16_t)src[1] << 8);
}
int16_t medve_snn_birth_i16(const uint8_t *src)
{
    uint16_t u=medve_snn_birth_u16(src);
    return u<=INT16_MAX?(int16_t)u:(int16_t)((int32_t)u-65536);
}
static uint32_t u32(const uint8_t *src)
{
    return (uint32_t)src[0] | ((uint32_t)src[1]<<8) |
           ((uint32_t)src[2]<<16) | ((uint32_t)src[3]<<24);
}
size_t medve_snn_birth_expected_bytes(size_t edges)
{
    if(edges>MEDVE_SNN_BIRTH_MAX_EDGES)return 0;
    return MEDVE_SNN_BIRTH_HEADER_BYTES +
           (MEDVE_SNN_N_IN*MEDVE_SNN_N_HID +
            MEDVE_SNN_N_EXC*MEDVE_SNN_BIRTH_ACTIONS +
            (MEDVE_SNN_N_HID+1) + 2*edges + 1024)*2u + 4u;
}
bool medve_snn_birth_decode(const uint8_t *bytes,size_t length,
                            medve_snn_birth_view_t *out)
{
    if(!bytes||!out||length<MEDVE_SNN_BIRTH_HEADER_BYTES+4u ||
       memcmp(bytes,"MBI1",4)!=0 ||
       medve_snn_birth_u16(bytes+4)!=1 ||
       medve_snn_birth_u16(bytes+6)!=MEDVE_SNN_BIRTH_HEADER_BYTES ||
       u32(bytes+8)==0 ||
       medve_snn_birth_u16(bytes+12)!=MEDVE_SNN_N_IN ||
       medve_snn_birth_u16(bytes+14)!=MEDVE_SNN_N_HID ||
       medve_snn_birth_u16(bytes+16)!=MEDVE_SNN_N_EXC ||
       medve_snn_birth_u16(bytes+18)!=MEDVE_SNN_BIRTH_ACTIONS ||
       u32(bytes+28)!=0)return false;

    const size_t edges=u32(bytes+20);
    const size_t expected=medve_snn_birth_expected_bytes(edges);
    if(!expected||expected!=length||u32(bytes+24)!=expected ||
       u32(bytes+length-4)!=medve_brain_crc32(bytes,length-4))
        return false;

    medve_snn_birth_view_t candidate={0};
    candidate.seed=u32(bytes+8);
    candidate.edges=edges;
    size_t off=MEDVE_SNN_BIRTH_HEADER_BYTES;
    candidate.birth_ih=bytes+off;off+=MEDVE_SNN_N_IN*MEDVE_SNN_N_HID*2u;
    candidate.birth_ho=bytes+off;off+=MEDVE_SNN_N_EXC*MEDVE_SNN_BIRTH_ACTIONS*2u;
    candidate.csr_rows=bytes+off;off+=(MEDVE_SNN_N_HID+1)*2u;
    candidate.csr_cols=bytes+off;off+=edges*2u;
    candidate.csr_weights=bytes+off;off+=edges*2u;
    candidate.noise=bytes+off;off+=1024u*2u;
    if(off!=length-4)return false;
    if(medve_snn_birth_u16(candidate.csr_rows)!=0 ||
       medve_snn_birth_u16(candidate.csr_rows+MEDVE_SNN_N_HID*2u)!=edges)
        return false;
    for(size_t h=0;h<MEDVE_SNN_N_HID;++h){
        const size_t start=medve_snn_birth_u16(candidate.csr_rows+2*h);
        const size_t end=medve_snn_birth_u16(candidate.csr_rows+2*(h+1));
        if(start>end||end>edges)return false;
    }
    for(size_t k=0;k<edges;++k)
        if(medve_snn_birth_u16(candidate.csr_cols+k*2u)>=MEDVE_SNN_N_HID)
            return false;
    *out=candidate;
    return true;
}
