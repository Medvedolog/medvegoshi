#pragma once

/* Waveshare board pack ea1460dd, esp32_s3_touch_amoled_1_8.
 * PA is active HIGH, unlike ES3C28P. No DIN is routed by this build. */
#define MEDVE_V1_AUDIO_MCLK 16
#define MEDVE_V1_AUDIO_BCLK 9
#define MEDVE_V1_AUDIO_WS 45
#define MEDVE_V1_AUDIO_DOUT 8
#define MEDVE_V1_AUDIO_PA 46
#define MEDVE_V1_AUDIO_PA_OFF 0
#define MEDVE_V1_AUDIO_CODEC_I2C 0x18 /* 7-bit; board pack lists 0x30 */
