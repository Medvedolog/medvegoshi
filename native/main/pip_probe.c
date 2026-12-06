/*
 * Linking probe for the genuine upstream MIT Pip-KeyPet C engine.
 * No emulation of a full Pip app: state is temporary and unsaved.
 */
#include "pip_probe.h"
#include "pet.h"
#include "face.h"
#include "voice.h"
#include "esp_log.h"

static const char *TAG = "medve_pip";

void medve_pip_probe(void)
{
    pet_t pet = {0};
    pet_init(&pet, INT64_C(1780000000), 0, UINT32_C(0x4D454456));
    int mood = pet_mood(&pet, 0);
    voice_init(16000);
    face_t face = {0};
    face.color = 0xFFFF;
    ESP_LOGI(TAG, "Upstream Pip C linked: state_version=%lu, mood=%d, face_bytes=%u, voice_busy=%d",
             (unsigned long)pet.version, mood, (unsigned)sizeof(face),
             (int)voice_busy());
}
