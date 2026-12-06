/* MIT-licensed Pip-KeyPet mood shapes adapted for native ES3C28P.
 * Shape definitions come from NovikovVisuals/Pip-KeyPet ui/pip.c.
 * This module is pure C: no LVGL, ESP-IDF or device I/O.
 */
#pragma once
#include <stdbool.h>
#include "face.h"
#include "moods.h"

/* Convert any of the original 46 Pip moods to an RGB565 face target.
 * Gaze and blink are current animation inputs. Returns false for a
 * mood outside PIP_MOOD_COUNT, leaving dst unchanged.
 */
bool medve_pip_mood_target(face_t *dst, int mood,
                           float look_x, float look_y, float blink);
const char *medve_pip_mood_name(int mood);
