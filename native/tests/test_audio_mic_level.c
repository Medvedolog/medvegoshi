#include "audio_mic_level.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    medve_mic_amplitude_t s={.level=79,.peak=555,.mean_abs=333};
    const medve_mic_amplitude_t original=s;
    assert(!medve_mic_amplitude_pcm16(NULL,2,&s));
    const int16_t zero[8]={0};
    assert(!medve_mic_amplitude_pcm16(zero,0,&s));
    assert(!medve_mic_amplitude_pcm16(zero,8,NULL));
    assert(!medve_mic_amplitude_pcm16(zero,4097,&s));
    assert(memcmp(&s,&original,sizeof(s))==0);
    assert(medve_mic_amplitude_pcm16(zero,8,&s));
    assert(s.level==0&&s.peak==0&&s.mean_abs==0);
    const int16_t full[4]={INT16_MIN,INT16_MAX,INT16_MIN,INT16_MAX};
    assert(medve_mic_amplitude_pcm16(full,4,&s));
    assert(s.level==100&&s.peak==32768&&s.mean_abs==32767);
    const int16_t half[4]={-16384,16384,-16384,16384};
    assert(medve_mic_amplitude_pcm16(half,4,&s));
    assert(s.level==50&&s.peak==16384&&s.mean_abs==16384);
    const int16_t quiet[4]={0,100,-100,0};
    assert(medve_mic_amplitude_pcm16(quiet,4,&s));
    assert(s.mean_abs==50&&s.peak==100&&s.level==0);
    const int16_t asym[4]={INT16_MIN,0,0,0};
    assert(medve_mic_amplitude_pcm16(asym,4,&s));
    assert(s.mean_abs==8192&&s.level==25&&s.peak==32768);
    puts("OK: PCM16 100-point level, no speech recording, full-scale and error bounds");
    return 0;
}
