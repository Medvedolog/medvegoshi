# N2l — Fresh-only Pip NVS and explicitly provisioned LittleFS

**Build verified by CI only; hardware untested.** Active compatibility
partition table remains `native/partitions.csv`. No mandatory COM-port
file migration, no FAT shrink, no writer to old legacy VFS.

## Architecture

- **NVS** (`nvs` label, existing 24 KiB partition) stores the small
  native Pip save under namespace `medve_pip`, key `state_v1`.
- **MGP1 v1** is an explicit 151-byte portable record with CRC32 and
  payload semantics validation; `pip_save_encode/decode` are unchanged.
  We never persist a compiler-specific `pet_t` memory image.
- **LittleFS** (`userdata`) is reserved for larger assets, per-app
  files and cached data. A LittleFS mount failure never formats Flash.
- **Dual 3 MiB OTA** app slots are in the *separate* fresh-install map.
  No legacy partition is reduced on an existing device.

NVS setup refuses a nonmatching partition map. If NVS initialization
fails, it does not call `nvs_flash_erase`. The usual app is available
without saving if storage cannot be initialized; this state must be
shown more explicitly in a future UI revision.

Pip load happens once when the LVGL preview is created. On CRC/version
failure, it starts with the existing disposable seed state. User feed, play, stroke and poke actions mark state dirty, and the UI
coalesces repeated events before writing an NVS checkpoint (15 seconds from
the first dirty event). Returning HOME attempts a checkpoint immediately.
While the Pip screen is open, simulated time is checkpointed about every
300 seconds. A failed NVS write remains visibly marked in the screen title
and retry attempts are throttled to no more than once per 10 seconds.
On the legacy profile the title reports that saves are unavailable and
no write is attempted. Sudden power loss can discard the most recent
uncommitted interactions; this is a deliberate write-endurance tradeoff. Writes use NVS
`nvs_set_blob` + `nvs_commit`. A failure logs an error and does not
rewrite or reformat storage. No trusted RTC exists yet: after boot, the
pet simulation resumes from the saved `pet.last` timestamp, without
claiming to model the elapsed wall-clock time while powered off.

## First use of a genuinely blank LittleFS partition

The regular firmware does not format storage. The separate
`CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING` flag is **disabled by
default**, depends on `CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM`, and is
compiled in the non-published experimental fresh profile in CI.

When that explicit profile is installed on a **brand-new clean Flash**,
the HOME menu has a `Хранилище (новое)` entry with two confirmations.
Before provisioning, the firmware checks:

1. Exact partition label/type/subtype/offset/size for `userdata`,
   `ota_0` and `ota_1`.
2. LittleFS has not already been mounted.
3. **Every byte** of the whole 9.875-MiB `userdata` partition reads as
   erased `0xff`. Any non-erased byte or read error refuses operation.
4. Only then calls the LittleFS register path with
   `format_if_mount_failed=true` to initialize the previously blank
   medium. The *normal* mount always sets this flag to **false**.

No call to the provision API occurs at boot. An old MicroPython FAT/VFS,
a previously initialized LittleFS volume, or a partially written
partition must **never** be autoformatted by this method.

## What this does not prove yet

The experimental firmware is not a user-ready factory installer.
The new partition layout requires flashing the first OTA app at
`0x20000`. It must not be used by a MedveGosher profile that expects
the old factory app at `0x10000`. The only published firmware in CI
is still the old-layout **diagnostic** build.

Hardware testing still needs to confirm: mount/format API behavior on
real ES3C28P, button/touch operation, power-cut resistance during
NVS commits and explicit blank provisioning, repeated boot persistence,
NVS wear after long-term use, and OTA app rollback. These tests are
not possible without the target device.

The old 256-byte dual-sector store, the experimental `native_store`
adapter, and N2g/N2i serial backup/migration tooling are **not**
connected to this native application path and should be treated as
historical experimental code, not prerequisites for gameplay.

## N2m — Pip checkpoint UX (source integrated, hardware untested)

The native Pip preview now distinguishes unavailable persistence, pending
changes, successful NVS commits, and failed commits in its existing title
without adding overlapping widgets to the 240x320 layout. The application
still uses the upstream `face.c` and `pet.c`, but its emotion choreography
is a MedveGoshi subset, not yet the full upstream Pip GUI. These changes
are source-level integration only until the fresh-layout CI and actual
ES3C28P hardware tests have passed.

## N2n — Boot Pip and protect invalid NVS snapshots (source-level)

The native LVGL shell now opens the Pip face by default when its PSRAM
canvas is available. The **Назад** control still returns to the HOME menu;
if canvas allocation fails, HOME remains the startup screen.

A missing NVS namespace/key is explicitly distinguished from a CRC-invalid,
unsupported or unreadable existing snapshot. Only an **EMPTY** record is
eligible for creating the initial Pip snapshot. A damaged record disables
Pip writes and shows **Пип C - ошибка данных**. The NVS backend independently
enforces the same rule for all callers: it reads and validates the existing
record before any commit. It never silently reformats, erases or overwrites
an invalid save. A dedicated, user-confirmed recovery/export workflow is
still required before invalid records can be repaired.

The Pip LVGL screen now updates its Russian mood/status labels only when
their content changes, rather than invalidating them every animation tick.

These changes are not hardware validated, and do not imply that the
legacy-layout diagnostic image has functioning saves. The fresh-install
OTA + NVS + LittleFS profile remains build-only and not archived as a
flash-ready release.

## N2o — Original Pip mood table (46 emotions), native 220x176 adapter

The exact original `mood_def_t moods[PIP_MOOD_COUNT]` table from Pip-KeyPet
`ui/pip.c` (upstream revision `b505d9393bd9`, MIT) is now vendored into
`components/pip_core/pip_mood_native.c`, separate from LVGL and device I/O.
All 46 shape profiles map to `face_t` from the existing upstream eye renderer.
The adapter preserves eye sizes, taper, tilt, roll, pupil geometry, color tint,
heart/blush, veins, tear effects, asymmetry and look bias. Proportions are
independently scaled for the native 220x176 canvas; this is intentionally
not a pixel-identical full-screen 466x466 upstream UI.

The native LVGL Pip page applies a smoothed transition to the resulting
targets, retaining the existing gaze/blink clock and original `face_draw()`.
A Linux host test exercises every original mood, checks shape bounds and
renders each one to RGB565. The ESP-IDF component includes this module in
both legacy diagnostic and fresh-build profiles.

This is NOT the complete 54 KiB `pip.c` state machine: upstream touch
choreography, interaction history, physical IMU, mic effects and full scene
overlays remain unported. No actual ES3C28P hardware tests have happened.
