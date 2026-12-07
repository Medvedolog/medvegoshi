# N2R — Native Ryska interactive preview

**Board:** ES3C28P (ESP32-S3, ILI9341 240x320, FT6336, 16 MiB Flash).
**Branch:** feature/medvegoshi-native.
**Status:** source-level interactive prototype with isolated NVS persistence on the verified fresh layout; real hardware not tested.

## Original artwork → native C

- Original Ryska geometry is `zoo/animals/ryska/face.py`.
- `native/tools/gen_ryska_frames.py` imports the original source **on the build
  host only** and records its draw calls (ellipse, rectangle, polygon, arc).
- 12 independent action/eye/mouth pose samples are generated as C geometry
  tables in `native/components/zoo_core/ryska_frames.inc`. The output is
  ignored by git and regenerated during CMake configuration.
- `native/components/zoo_core/ryska_art.c` interprets the read-only geometry
  and paints directly into an RGB565 canvas. It has no heap allocation,
  Python runtime, filesystem I/O, network access or NVS dependency.
- The display uses the source outline/color layers and sprite motions, with
  1/4-pixel source coordinate quantization. As the original runtime uses
  other drawing primitives and antialiasing, a comparison on physical hardware
  is still necessary; this is **not a promise of pixel-perfect rendering**.

## Interactive behaviour

- Home → «Мои зверята» lists all 14 identity-preserving Zoo entries.
- «Рыська» opens a separate native C LVGL page with touch-to-stroke,
  «Гладить», «Кормить», «Играть» and «К зверятам».
- The game invokes the **real upstream C** pet.c model on a **separate
  RAM pet_t**. Feed/play/stroke affect hunger, fun and love; animated
  greetings, meals, jumps and walking are rendered as original-source poses.
- Only a different canvas image is painted when the displayed pose changes.
  The UI task owns rendering and LVGL display flush. The original C Pip
  model and its NVS record are **never touched** by Ryska navigation.
- If PSRAM is insufficient, the menu shows a passive disabled/diagnostic
  entry; no half-constructed playable character is opened.

## Safeguards and current limitations

- Ryska now saves its C `pet_t` as a CRC-validated `MGP1` snapshot in
  the dedicated **`medve_ryska/state_v1`** NVS record when the exact
  fresh-install partition map has been verified. Pip continues to use
  **`medve_pip/state_v1`**. There is no cross-pet load/write/migration.
- The default legacy diagnostic partition profile does not mount NVS and
  Ryska continues in RAM-only mode. On the fresh profile a missing record
  receives an initial checkpoint after 15 seconds of screen activity
  (or when leaving), later interactions are batched, and a five-minute
  active-screen heartbeat advances the persisted virtual clock.
- A failed write is retried at most once per 10 seconds during active use;
  exit explicitly attempts a final checkpoint. Failed/unsupported/corrupt
  records cannot be replaced by a new state: the NVS API independently
  enforces fail-closed read-before-write. The interface displays save
  status separately from the character's gameplay messages.
- **There is no trusted RTC yet**. While unpowered, real-world elapsed time
  cannot be calculated; Ryska resumes from the timestamp saved at the
  previous session instead of inventing elapsed hours.
- Full original Zoo lifecycle, independent persistent slots, day/night
  progression based on a trusted RTC, 14 full gameplay ports and native
  Ryska sound are **not implemented**. Keep the existing MicroPython Zoo
  untouched until complete migration and hardware validation.
- CI tests reproduce the geometry from source, render all 12 poses with the
  native painter, check valid buffers and reject duplicate/empty frames.
  A host fake NVS backend directly compiles the real Pip and Ryska storage
  wrappers and checks missing namespaces, separate records, corrupt CRC,
  read errors and interrupted commits.
  The existing 14-ID catalogue integrity test now expects two real
  interactive entries: Pip and Ryska.
- Default CI archives are diagnostic/read-only; they are **not** an approved
  factory image for flashing over saved pets. Do not erase flash or switch
  partition layouts without a verified backup and a validated recovery plan.

## Host regression

```bash
python3 native/tools/gen_ryska_frames.py
python3 native/tools/gen_ryska_frames.py --check
mkdir -p build/pip-host
cc -std=c11 -O2 -Wall -Wextra -Werror \
  -I native/components/zoo_core \
  native/tests/test_ryska_art.c \
  native/components/zoo_core/ryska_art.c \
  -lm -o build/pip-host/ryska-art-test
build/pip-host/ryska-art-test
```

ESP-IDF CMake regenerates `ryska_frames.inc` automatically on configure;
there is no need to run Python on the ESP32.
