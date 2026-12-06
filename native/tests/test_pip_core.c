/*
 * Host regression for MedveGoshi Native's original MIT Pip-KeyPet C modules.
 * Builds with cc/clang, no ESP-IDF, no hardware or MicroPython.
 * Coverage: lifecycle, interaction, real RGB565 eye raster, PCM voice generator.
 * Writes a deterministic PPM of neutral eyes for offline visual inspection.
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pet.h"
#include "face.h"
#include "voice.h"
#include "moods.h"

enum { W = 220, H = 176, AUDIO_RATE = 16000, PCM_N = 256 };

static void pet_case(void)
{
    pet_t pet = {0};
    const int64_t start = INT64_C(1780000000);
    pet_init(&pet, start, 0, UINT32_C(0x4D454456));
    assert(pet.version == PET_VERSION);
    assert(pet.last == start);
    assert(pet.food >= 0.0f && pet.food <= 1.0f);
    const float food_before = pet.food;
    (void)pet_event(&pet, PET_FEED);
    assert(pet.food >= food_before);
    (void)pet_event(&pet, PET_STROKE);
    pet_update(&pet, start + 60, 0);
    assert(pet.last == start + 60);
    assert(pet_mood(&pet, 0) >= 0 && pet_mood(&pet, 0) < PIP_MOOD_COUNT);
    printf("pet: version=%lu, food=%.3f, state=%d\n",
           (unsigned long)pet.version, (double)pet.food, pet_mood(&pet, 0));
}

static void face_case(const char *path)
{
    face_t f = {0};
    f.color = 0xffff;
    f.pupil_color = 0x18c3;
    f.heart_color = 0xfa2f;
    f.shading = 0.0f;
    for (int i = 0; i < 2; ++i) {
        eye_t *e = &f.eye[i];
        e->x = i ? 158.0f : 62.0f;
        e->y = 87.0f;
        e->w = 64.0f;
        e->h = 92.0f;
        e->depth = 36.0f;
        e->pw = 0.35f;
        e->ph = 0.37f;
        e->glint = 1.0f;
        e->yaw = i ? 0.12f : -0.12f;
    }
    uint16_t *pixels = calloc((size_t)W * H, sizeof(*pixels));
    assert(pixels);
    face_rect_t changed = face_draw(&f, pixels, W, H);
    assert(changed.x2 >= changed.x1);
    assert(changed.y2 >= changed.y1);
    int painted = 0, pupils = 0;
    for (int i = 0; i < W * H; ++i) {
        painted += pixels[i] != 0;
        pupils += pixels[i] == 0x18c3;
    }
    assert(painted > 1000 && painted < W * H);
    assert(pupils > 10);

    FILE *out = fopen(path, "wb");
    assert(out);
    fprintf(out, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; ++i) {
        uint16_t v = pixels[i];
        uint8_t rgb[3] = {
            (uint8_t)((((v >> 11) & 31) * 255) / 31),
            (uint8_t)((((v >> 5) & 63) * 255) / 63),
            (uint8_t)(((v & 31) * 255) / 31)
        };
        assert(fwrite(rgb, 1, 3, out) == 3);
    }
    assert(fclose(out) == 0);
    free(pixels);
    printf("face: %d nonblack, %d pupil pixels, screenshot=%s\n", painted, pupils, path);
}

static void voice_case(void)
{
    voice_init(AUDIO_RATE);
    voice_set_volume(0.35f);
    voice_say(VOICE_HAPPY);
    int16_t block[PCM_N];
    uint64_t energy = 0;
    int audible_blocks = 0;
    for (int i = 0; i < 80; ++i) {
        bool voiced = voice_render(block, PCM_N);
        audible_blocks += voiced;
        for (int j = 0; j < PCM_N; ++j) {
            int32_t sample = block[j];
            energy += (uint64_t)(sample * sample);
        }
    }
    assert(audible_blocks > 0);
    assert(energy > 100000);
    printf("voice: blocks=%d energy=%llu\n",
           audible_blocks, (unsigned long long)energy);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    pet_case();
    face_case(argv[1]);
    voice_case();
    puts("Pip C native regression: OK");
    return 0;
}
