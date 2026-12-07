/* N4F3: integer-only mono PCM amplitude for the ES8311 LAB.
 * Not a sound-pressure calibration, speech recognizer or sound classifier.
 * Input must be one real, fully received PCM16 frame (not synthetic).
 * 0..100 is linear PCM envelope, NOT acoustic dB or sound-event category.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t level; /* normalized mean absolute PCM, not dB SPL */
    uint16_t peak; /* maximum absolute signed 16-bit PCM sample */
    uint16_t mean_abs;
} medve_mic_amplitude_t;

static inline bool medve_mic_amplitude_pcm16(const int16_t *samples,
                                             size_t n,
                                             medve_mic_amplitude_t *out)
{
    if(!samples || !out || n==0 || n>4096)return false;
    uint64_t sum=0;
    uint32_t peak=0;
    for(size_t i=0;i<n;++i){
        int32_t sample=samples[i];
        uint32_t amp=(uint32_t)(sample<0 ? -sample : sample);
        sum+=amp;
        if(amp>peak)peak=amp;
    }
    const uint32_t mean=(uint32_t)(sum/n);
    uint32_t linear=(mean*100u+16384u)/32768u;
    if(linear>100)linear=100;
    const medve_mic_amplitude_t next={
        .level=(uint8_t)linear,
        .peak=(uint16_t)peak,
        .mean_abs=(uint16_t)mean
    };
    *out=next;
    return true;
}
