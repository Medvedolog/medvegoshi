/* Host-only regression: every original Pip mood must produce a safe face. */
#include "pip_mood_native.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 220, H = 176 };

int main(void)
{
    face_t face = {0};
    uint16_t *pixels = calloc((size_t)W * H, sizeof(*pixels));
    assert(pixels);
    int seen = 0, images = 0;
    for (int mood = 0; mood < PIP_MOOD_COUNT; ++mood) {
        const char *name = medve_pip_mood_name(mood);
        assert(name && name[0]);
        assert(medve_pip_mood_target(&face, mood, 0.0f, 0.0f, 0.0f));
        assert(face.eye[0].w > 10.0f && face.eye[0].w < 110.0f);
        assert(face.eye[1].w > 10.0f && face.eye[1].w < 110.0f);
        assert(face.eye[0].h > 5.0f && face.eye[0].h < 150.0f);
        assert(face.eye[0].lid >= 0.0f && face.eye[0].lid <= 1.0f);
        assert(face.eye[1].lid >= 0.0f && face.eye[1].lid <= 1.0f);
        for (int j = 0; j < 4; ++j) face.drawn[j].x2 = -1;
        memset(pixels, 0, (size_t)W * H * sizeof(*pixels));
        (void)face_draw(&face, pixels, W, H);
        unsigned count = 0;
        for (int k = 0; k < W * H; ++k) if (pixels[k]) ++count;
        if (count) ++images;
        ++seen;
    }
    assert(seen == PIP_MOOD_COUNT);
    assert(images > 30);
    assert(medve_pip_mood_target(&face, PIP_LOVE, 0, 0, 0));
    assert(face.eye[0].heart > 0.9f);
    assert(medve_pip_mood_target(&face, PIP_ASLEEP, 0, 0, 0));
    assert(face.eye[0].lid >= 0.99f);
    assert(medve_pip_mood_target(&face, PIP_RAGE, 0, 0, 0));
    assert(face.color != 0xFFFFu);
    assert(medve_pip_mood_target(&face, PIP_PUZZLED, 0, 0, 0));
    assert(fabsf(face.eye[0].lid - face.eye[1].lid) > 0.05f);
    assert(!medve_pip_mood_target(&face, -1, 0, 0, 0));
    assert(!medve_pip_mood_target(&face, PIP_MOOD_COUNT, 0, 0, 0));
    assert(medve_pip_mood_name(-1) == NULL);
    free(pixels);
    printf("original Pip moods: %d / %d drawn\\n", seen, images);
    return 0;
}
