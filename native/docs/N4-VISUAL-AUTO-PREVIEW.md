# N4 — three playable hardware-test modes (ES3C28P)

Status: **implemented in source, hardware not yet tested**. The first
experiment remains a visual-only neural response, not full autonomy.

## One LAB-capable firmware, three manually selected states

1. **Обычная игра (normal):** LAB paused/off; Pip and Ryska use their
   own native C gameplay, sprites, HUD, curtain and independent NVS.
2. **Теневой LAB (shadow):** enable the LAB in Diagnostics. The original
   Companion Cerebro runs in a low-priority worker with PSRAM and copied
   FT6336/game events; results appear in Diagnostics, never control pets.
3. **Авто-мимика по касанию (experimental):** only when both separate
   compile flags `CONFIG_MEDVE_NATIVE_SNN_LAB=y` and
   `CONFIG_MEDVE_NATIVE_SNN_VISUAL_AUTO=y` are set AND the operator has
   started LAB AND pressed the separate `Авто-мимика: выкл` button.
   After a *new real* pet touch/feed/play/stroke event, a fresh neural
   decision may show one of a small visual-only repertoire on the
   currently visible Pip or Ryska screen. The default firmware lacks
   both experimental features.

## Rules and limitations

- An owner event must be newer than auto consent and 2.5–8 seconds old.
  The source decision must follow that event and be <=1.75 s old.
- At most one visual cue per owner event, at most one every 15 seconds.
  The cue expires after 1.2 seconds. Unsupported or absent pose: silence
  and no animation.
- Real owner reaction, pending game animation, active curtain or another
  neural preview blocks auto. Disabling auto/pausing LAB cancels cue.
- There is **no** automatic `pet_event`, changes to `pet_t`, sound
  playback, NVS/LittleFS write, brain export or persistent mode setting.
- Original Companion action expressions are mapped to approximate
  **native** Pip emotions/Ryska poses; original `Vida` animation logic
  has not been ported in full.
- The LAB's battery, time-of-day, audio and IMU are surrogate/unknown.
  This demo is NOT permitted to drive autonomous needs or hardware
  decisions. Even visually eligible actions are exploratory and may be
  influenced by such untrusted context. Full autonomous mode requires
  explicit sensor-availability masks, physical tests and learning-state
  persistence design.
- All UI calls remain in the one LVGL owner; worker never touches LCD,
  I2C, I2S, GPIO, Flash or pet state.

## Hardware gate

Before first flash, save full flash/partition/NVS backup and verify
device layout against the firmware bundle. Never provision existing
LittleFS. Confirm default firmware still has SNN_LAB=n, VISUAL_AUTO=n,
PIP_AUDIO=n. For a disposable lab board, compile LAB+VISUAL_AUTO
manually and do not distribute the binary as a factory update. Verify
menu scrolling, 240x320 Russian labels, both pet screens, curtain/HUD
priority, 20 pause/resume iterations, stale decisions, sound OFF, and
the metrics in `N3F4-ES3C28P-HARDWARE-ACCEPTANCE.md`. Actual hardware
success must not be inferred from GitHub Actions alone.

## Downloadable diagnostic binary

The Actions `native-build` job archives a **separate** artifact named
`medvegoshi-es3c28p-N4-NEURAL-VISUAL-LAB-UNTESTED` with the N4 lab app
binary, original-layout partition-table binary, `sdkconfig`, map,
`SHA256SUMS` and safety notice. This is NOT a factory image, not an OTA
release, and not a substitute for checking the complete flash backup,
board identity, storage layout, and ESP-IDF bootloader compatibility.
The archived default application remains SNN OFF and silent.

## N4F1 — source-scoped owner interactions

Each physical Pip and Ryska game callback now submits an explicit
`MEDVE_SNN_PET_PIP` or `MEDVE_SNN_PET_RYSKA` source tag. Only the
latest accepted source can authorize a visible cue on its own active
screen. A second pet's physical event revokes the first pet's visual
authorization, and pause/resume clears the source metadata. Anonymous
shadow learning events do not authorize any cue.

**Crucial distinction:** this change prevents *visual cross-pet
misrouting*, not learned-weight cross-contamination. The LAB still owns
**one shared disposable seed=1 Cerebro**, which receives owner events
from both pets. Separate neural PSRAM contexts and independent,
versioned learned-brain checkpoints remain required before this can
be called independent autonomous animal personalities. These changes
do not modify either existing `medve_pip` or `medve_ryska` NVS state.

## N4F2 — actual ES3C28P sensors, voltage provenance

Official LCDWIKI hardware has onboard MEMS microphone through ES8311 ADC,
FT6336 touch, GPIO9 battery voltage ADC (resistor divider x2), BOOT key
and SDMMC slot. It has **no populated IMU or external RTC**. Python
`ports/es3c28p.py` already reads GPIO9 but its SoC is unknown.

- Native C now samples real ADC1_CH8 / GPIO9 at most once per 5s
  while LAB runs. ESP-IDF 5.5 eFuse curve fitting is required;
  if unavailable or invalid, voltage is **unavailable**, not invented.
- Measured mV are copied into the SNN worker result and shown as
  voltage. Readings older than 10s are not identified as current.
- The neural encoder still needs a battery **percentage** that
  cannot be derived reliably from single voltage under unknown load,
  so it retains a LAB-only explicitly marked surrogate. Production
  automatic battery actions remain prohibited until a validated
  SoC estimator and charge status exist.
- The microphone physically exists. PCM capture, DSP sound-level
  calibration and conflict-free RX/TX codec ownership remain work to
  complete; a codec ID read is NOT a microphone measurement.
- Board voltage must be compared with a multimeter on hardware.
  No physical confirmation is claimed by this commit.
