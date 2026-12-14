# MedveGoshi Native — ESP-IDF N1c LVGL prototype (ES3C28P)

**EXPERIMENTAL / HARDWARE UNTESTED.** Native CI now also archives a
separate **fresh-layout laboratory kit** with bootloader, verified partition
table and OTA_0 app. This is **NOT** a MedveGosher one-click factory image
and must not be used as an in-place migration of existing MicroPython
devices. See [N2T lab bundle](docs/N2T-FRESH-LAB-KIT.md).

The build uses ESP-IDF 5.5.2 and targets only LCDWIKI ES3C28P. Pip and
Ryska have independent C touch-interactive screens. The other 12 play on the
[shared native Zoo lifecycle screen](docs/N3-ZOO-ADULT-ROSTER.md) with original
art and isolated life/care saves. All use distinct NVS keys or namespaces on
the experimentally verified fresh layout; the legacy
diagnostic firmware remains read-only. Independent host tests verify the
save isolation and the fresh image manifest. Physical tests pending. The current `main` and `feature/russian-game-ui` MicroPython projects are **unchanged**.

This folder is the first *real C firmware source* for the gradual, unified native migration specified in [the migration TZ](../docs/MEDVEGOSHI-NATIVE-MIGRATION-TZ.md). It targets **LCDWIKI ES3C28P** (ESP32-S3, ILI9341 SPI 240×320, FT6336 family touch, ES8311, 16 MiB flash). Do not use this build for Waveshare IPS 1.83 or AMOLED V1/V2.

## Выбор зверят по картинкам

В «Моих зверятах» у всех 14 строк есть неподвижный портрет из исходной
графики. Изображения 28×28 занимают 21,4 КиБ во Flash, не требуют отдельного
кадрового буфера и не обновляются таймером. При этом нажимается вся строка,
а предупреждения о записи стоят рядом с именем. Порядок, маршруты Пипа
и Рыськи и сохранения Zoo не меняются.

## Яйцо-сюрприз

**Мои зверята → Сюрприз** выбирает случайного нового питомца из общего Zoo
(не Пип и не Рыська). Нужна подготовленная новая разметка и хранилище
ES3C28P. Если яйцо уже начато, та же кнопка продолжает его: выбор закреплён
до показа яйца. Греть яйцо можно касаниями; имя и спрайт откроются
только после записи вылупления. Пока яйцо не вылупилось, новые именные
слоты не открываются, а существующие питомцы доступны.

Слот с прогрессом, ошибкой чтения или данными обучения не перезаписывается.
Если места нет, «Сюрприз» ничего не удаляет. Новый ключ резервирования не
меняет формат прежних сохранений. На плате ещё надо проверить реальный
перезапуск до и после вылупления; тест на ПК имитирует сбои записи.

## Диагностика режима «Сам»

В сборке ES3C28P с включённым Zoo Companion откройте взрослого или пожилого питомца из общего Zoo,
включите **Сам** и нажмите **Ум** справа под шторкой. Повторное нажатие
закроет панель. В ней видны текущее решение мозга, сон, местное время и
семь показателей: голод, энергия, настроение, скука, привязанность,
любопытство и тревога. Значения показаны в целых баллах; в движке они
хранятся в десятых. До первого решения или при задержке вместо старых
данных отображается «Жду данные». Неустановленное время не подменяется
полночью.

Панель не меняет обучение, сохранения и правила выбора действий. Снимок
берётся из потока того же питомца, который принял решение. Пип и Рыська
используют отдельные экраны и этой панели пока не имеют. Это первый
экран по мотивам Capigoshi «Raio-X», а не полный перенос графиков,
истории наград и карты привычек.

На плате проверьте: открыть «Ум», дождаться обновления, закрыть, проверить
касание питомца и повторить с другим зверьком. Для сравнения с MicroPython
используйте тех же питомца, время и последовательность действий; значения
в Raio-X поделите на 10 для сравнения с целыми баллами здесь.

## Historical N0/N1 bring-up (not current scope)

- Runs under **ESP-IDF v5.5.2**, no MicroPython runtime on device.
- Initializes the existing ES3C28P ILI9341 panel pins and draws eight 40-pixel RGB565 bands at SPI 40 MHz. Backlight is activated only after drawing.
- Resets/probes FT6336-compatible touch at I2C 0x38 and logs RAW coordinates on tap/move/release.
- Probes ES8311 at I2C 0x18; reads ID registers 0xFD (expected 0x83) and 0xFE (expected 0x11) **without modifying codec registers**.
- Holds FM8002E amplifier **disabled (GPIO1 high)** from the start of `app_main()`. When explicitly enabled by Kconfig, the codec library temporarily controls PA with inverted polarity and it is disabled again on exit.
- Uses a 19.2 KiB internal DMA line buffer, not a 153.6 KiB framebuffer. Logs free internal heap/PSRAM. No NVS writes and no VFS mount.

**New N1 experimental source:** `main/audio_es8311.c` provides optional 16-kHz 16-bit stereo I²S DMA, ES8311 setup via pinned `esp_codec_dev` 1.6.2, MCLK GPIO4 at 256fs, active-low GPIO1 PA control, and one 880-Hz/800-ms sine diagnostic. Build option `CONFIG_MEDVE_NATIVE_AUDIO_SMOKE` is **OFF by default**, so the archived CI firmware remains silent. Neither audio playback nor codec register programming has been physically validated. No production mixer, voice playback or audio-recording API is available yet.

**N1c native UI:** LVGL 9.3.0 scrollable Russian HOME (7 items) plus working diagnostics/back navigation; unported Zoo/Pip/CatWalk/other items are disabled on purpose. The UI uses a generated OFL raster Cyrillic font from the existing MedveGoshi assets, RGB565 16-row DMA partial redraws, and FT6336 touch. All UI hardware operation still awaits a physical test.\n\n**N2 foundation:** `components/pip_core/` compiles the vendored, upstream MIT Pip-KeyPet `pet.c`, `face.c` and `voice.c` directly into ESP-IDF with no MicroPython glue. `main/pip_probe.c` confirms the native symbols and logs a disposable non-persisted pet state. **N2a interactive preview:** the original `face_draw()` now paints both eyes to a 220×176 RGB565 LVGL canvas in PSRAM, with live eye movement and genuine `pet_event(PET_STROKE/PET_FEED)` integration. HOME enables `Пип C-ядро` only if canvas allocation succeeds, and the preview offers `Ласка`, `Кормить`, `Играть`, `Назад`; tapping the eyes triggers a surprised reaction and blinking is generated periodically. The prototype still has no save writes, no original full Pip GUI/mood choreography, no audio output and no RTC synchronization; the on-screen title explicitly says `демо`. The simulated clock is monotonic relative to boot and used only for temporary state. Events affect genuine `pet_t` C state; no save-write interface is activated.\n\n**Not implemented**: microphone, complete Pip app, working Zoo/CatWalk, save migration, Wi-Fi, OTA. Those are N1–N6 tasks, not hidden capabilities in this prototype.

## Build locally (not flash)

Install and export **ESP-IDF 5.5.2**, then from repository root:

```bash
python3 native/tools/check_board_contract.py
cd native
idf.py set-target esp32s3
idf.py build
```

Generated app: `native/build/medvegoshi_native.bin`. Also retain `build/medvegoshi_native.map` for Flash budget. Do not copy the existing MicroPython `es3_game_app.py` into this firmware.

To compile a **manually enabled audible diagnostic** (for a dedicated lab board only): `idf.py menuconfig` → `MedveGoshi Native diagnostics` → `Enable experimental ES8311 speaker sine test at boot`. Then run `idf.py build`. This mode is disabled in published CI archives. The PA wiring, gain and MCLK must be checked before powering an external speaker.

A branch-specific GitHub Actions workflow builds the app with audio smoke disabled and archives **UNTESTED** artifacts. CI compilation is not proof of actual touch, display or codec operation.

## Flash safety

**Do not install this N0 binary onto an ESP32-S3 containing valuable saved pets without a complete verified backup.** There is no automatic migrator or rollback yet. A full factory flash, `erase_flash` or `idf.py flash` may replace firmware/bootloader/partitions or delete access to legacy data. The temporary partition table deliberately mirrors the legacy 16 MiB layout, but layout equality **does not** establish runtime compatibility.

The build workflow runs `idf.py build` only. It never uploads firmware to a device, generates a one-click factory image, or tags the binary `installable`. Device flashing/verification is a separate manual, explicitly authorized step after backups and the N1 hardware checklist.

## Pin map / upstream reference

See `main/board_es3c28p.h`. LCD SCK12/MOSI11/CS10/DC46/BL45, FT6336 I2C SCL15/SDA16/RST18/INT17, ES8311 address 0x18, PA GPIO1 active-low. For later I2S: MCLK4/BCLK5/WS7/DOUT8/DIN6 (16 kHz).

Hardware reference: [jmlapido's Xiaozhi LCDWIKI 2.8 port](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8/blob/main/README_LCDWIKI_ESP32S3_2.8.md).
Current MedveGoshi audio analysis: [ES8311 audit](../docs/ES3C28P-ES8311-XIAOZHI-AUDIO-AUDIT.md).

## Next milestones

1. **N1a:** run this screen/touch/read-only ES8311 baseline on real ES3C28P and log results. Confirm panel orientation/color and touch mirror.
2. **N1b:** source for native ES8311/ESP-IDF I2S TX, MCLK4, DMA and amplifier sequencing + opt-in 880 Hz sine is present. Verify it on hardware; then add a stable mixer and native Pip voice, listen under graphics load. No guesswork about clock regs.
3. **N1c:** LVGL 9 Russian HOME and diagnostic navigation implemented; physical screen orientation/touch calibration and overlap tests outstanding.\n4. **N2a:** original C eye renderer + pet model on native LVGL demo canvas; verify performance, touch and RAM on hardware, then implement the full upstream Pip lifecycle and persistence.
5. **N2b–N6:** full original Pip C/LVGL, native Zoo engine+14 pets, lawful CatWalk integration, optional local voice AI and final migration with rollback.

Upstream Pip and CatWalk are not bundled in this N0 binary; CatWalk's PolyForm Noncommercial license needs a separate distribution decision.
\nThe generated `native/main/medve_ru_font.c` is a host build artifact: `python3 native/tools/gen_lvgl_font.py` must be run before `idf.py build`. It contains no font file, only derived raster glyphs under the SIL OFL 1.1 terms.\n
## Host-only Pip regression (no hardware)

The native CI includes a second `pip-host-tests` job. It compiles the vendored original `pet.c`, `face.c`, `voice.c` using ordinary Linux C and verifies pet updates, 220×176 RGB565 output and non-silent generated voice samples; an offline PPM render is archived for visual review. To run locally:

```bash
mkdir -p build/pip-host
cc -std=c11 -O2 -Wall -Wextra -Werror -I zoo/upstream/pip/ui \\
  native/tests/test_pip_core.c \\
  zoo/upstream/pip/ui/pet.c zoo/upstream/pip/ui/face.c \\
  zoo/upstream/pip/ui/voice.c -lm -o build/pip-host/pip-regression
build/pip-host/pip-regression build/pip-host/pip-neutral.ppm
```

This test is not a substitute for testing the ILI9341, FT6336, OPI PSRAM or ES8311. The generated PPM is a host artifact, **not** a screenshot of the running ESP32 firmware.

## Experimental Pip speaker path (N2b prototype)

The original `voice.c` is now wired to a **separate, bounded FreeRTOS audio-event queue**. The Pip screen issues nonblocking sound requests for touch (poke), affection, feeding, and play. A dedicated task synthesizes 16 kHz PCM and sends stereo samples through the ES8311 + I2S TX/DMA prototype. The UI/animation task does **not** call `voice_render()` or write to I2S.

This path is disabled by default via `CONFIG_MEDVE_NATIVE_PIP_AUDIO=n`, independently of the older one-shot `CONFIG_MEDVE_NATIVE_AUDIO_SMOKE`. Enable only on a dedicated test board after confirming GPIO1 amp inversion, speaker wiring and codec clocks. Normal CI outputs neither sound nor save data.

**Engineering limitation:** this is a laboratory path, **not** the final persistent audio service. Codec construction/teardown happens for each request and lifecycle/ownership cleanup needs audit under repeated events before enabling audio for general users. There is no hardware-tested volume curve, mixer, latency measurement or codec-state recovery. The legacy VFS is never mounted or changed.

## N2c: persistent ES8311 Pip voice session (experimental)

`native/main/audio_pip_service.c` replaces **per-sound codec construction** with a single task-owned codec/I²S session. The queue stays bounded to four events; normal UI calls never block on I²S. Between utterances, the amplifier stays OFF (GPIO1 high) and I²S TX is disabled. Each utterance starts clocks, pre-rolls silent PCM with the PA disabled, gates PA on only during synthesis, then sends a silent tail and disables PA/clock. On write/clock failure the task stops and rejects further commands rather than repeatedly recreating objects.

This path still requires physical tests for clicks, PA inversion, and clock stability; it is **off by default** (`CONFIG_MEDVE_NATIVE_PIP_AUDIO=n`). The boot-only error path deliberately fails closed with PA off; comprehensive codec object teardown and error recovery will be audited before a production release. The one-shot smoke test remains a separate lab-only diagnostic.

## N2d: host-verified portable Pip save format (no device writes)

`components/pip_core/pip_save.c` defines an explicit 151-byte **MGP1 / v1** binary record: 16-byte header with schema/PET_VERSION, exact payload length and standard CRC32, followed by 135 bytes of little-endian typed fields. It is not a raw `pet_t` image and does not depend on structure padding. The decoder checks field ranges, rejects unknown versions, rejects truncated or corrupt records and leaves the destination state untouched on failure.

`native/tests/test_pip_save.c` tests exact roundtrips, CRC known vector, all truncation boundaries and every single-byte corruption as part of the Linux host CI. No NVS/FAT/LittleFS write, mount, partition edit or automatic conversion is wired to the firmware yet. The future storage layer must use dedicated, versioned slots and a verified backup before enabling persistent writes. This format is **not** automatically compatible with existing Pip JSON saves.

## N2e: two-slot recovery journal (host-only, no flash mounting)

`components/pip_core/pip_slots.c` holds **two independent 256-byte slots**, each containing the validated MGP1 record, generation number, additional CRC32 and a terminal commit marker. `pip_slots_choose()` ignores bad/partial records and selects the latest intact generation; `pip_slots_prepare()` constructs the replacement image for the inactive slot **without writing any storage**. Validation is transactional.

The native CI now simulates interruption after each byte when writing either slot, corruption of the newest record, fallback to its predecessor and invalid-state rejection. These are **in-memory simulations**; they do not prove physical flash atomicity, flash wear endurance, brownout behavior or LittleFS/NVS compatibility. The eventual backend must preserve the active slot, write and verify the inactive slot, and only then acknowledge persistence. A dedicated native partition must be designed and backup/migration specified before installing on any real device; the existing 14 MiB MicroPython VFS remains completely untouched.

## N2f — simulated transactional two-sector storage and migration gate

`components/pip_core/pip_store.c` provides backend-neutral transactional commit and recovery against **two independently erasable 4-KiB sectors**, each containing one 256-byte journal entry. The inactive sector is erased first; its record body is written and verified; the terminal `DONE` marker is written last and the complete record is verified before acknowledging success. No Flash operation is hooked into `app_main()` or the Pip UI.

`tests/test_pip_store.c` simulates NOR 1-to-0 flash programming, every one of 4352 possible interruption points during erase/write, rollback to the last complete generation, corruption despite a reported successful write, and the guarantee that invalid pet state never causes an erase. `tools/check_storage_proposal.py` validates the proposed future 128-KiB `native_store` region without changing the active partition table.

**Do not flash the proposal directly.** The current 16-MiB layout is fully occupied; allocating a new partition requires shrinking the 14-MiB legacy VFS and file-level migration. Read the [migration gate](docs/N2F-FLASH-MIGRATION.md) before considering any physical installation. These stages are host simulations and ESP-IDF **compilation**, not hardware-verified persistence.

The optional ESP-IDF adapter `main/pip_flash_adapter.c` is compiled with a strict **compile-time default-OFF** gate `CONFIG_MEDVE_NATIVE_STORE_EXPERIMENTAL`. Even if explicitly enabled, it is not called by `app_main()` or the UI. Its open operation checks label `native_store`, subtype `0x40`, offset `0xFE0000`, size `0x20000` and that the partition is not encrypted. It refuses to open against the active legacy partition table, and its I/O callbacks are limited to the first two 4-KiB sectors. No migration or save writes happen in a standard firmware boot.

## N2g: offline legacy VFS export-bundle verification and restoration

The host-only `tools/vfs_bundle.py` creates a versioned ZIP + canonical
manifest from an **already exported directory** of legacy files, verifies
every file against SHA256 and restores into a new destination directory.
It rejects existing destinations, bad paths, symlinks, duplicate ZIP
members, unlisted data and truncated packages. Automated tests cover
Unicode, empty files, binary data, reserved-looking filenames and hostile
input. CI runs `tools/test_vfs_bundle.py` before compiling firmware.

See [N2G-VFS-FILE-MIGRATION.md](docs/N2G-VFS-FILE-MIGRATION.md) for the
exact four-command workflow, restoration checks and remaining migration
requirements. A raw 16-MiB ESP32 dump **cannot** be passed to
`vfs_bundle.py` as a substitute for exporting individual FAT files.

No application call path writes to legacy VFS, activates the proposed
partition, imports files onto a device, or converts older pet-save formats.

## N2h: read-only on-device MicroPython VFS export (host CLI + in-RAM agent)

`tools/micropython_vfs_export.py` opens MicroPython raw REPL over serial
(using optional `pyserial`), injects `tools/micropython_vfs_agent.py`
**into RAM only**, and exports the selected mounted VFS path as bounded
hex-encoded serial records with original-device SHA256 per file. The
host validates each byte count and hash before passing its private staging
directory to N2g's existing verified ZIP packer. It refuses to overwrite an
archive. The board agent never writes to the filesystem, installs modules
or modifies partition tables; only the running application is interrupted
while raw REPL is active. The correct FAT mount path must be confirmed for
the installed MicroPython firmware.

See [N2H-SERIAL-VFS-EXPORT.md](docs/N2H-SERIAL-VFS-EXPORT.md) for the
serial-port commands, prerequisites, host tests, and remaining hardware
validation gates. This is NOT a raw-flash dumper, a standalone serial
flasher, or a mechanism to restore onto an ESP32.

**N2h+ safety gate:** two independent serial VFS scans (path/type/size/SHA256) must agree before the verified ZIP is published. `--device-root` is mandatory; the exporter attempts raw REPL cleanup even when transfer fails. Hardware serial tests remain outstanding.

## N2i: conservative compatibility inventory and exact host restore audit

`tools/vfs_compat_report.py` opens a previously verified N2g/N2h ZIP,
produces a JSON list of paths, types, sizes and SHA256 hashes, and flags
possible Pip, Zoo, CatWalk and settings files for **manual** schema
review. It never assumes that older saves are compatible with native
`MGP1` or converts them. Reports always set `migration_approved=false`.

`tools/vfs_restore_audit.py` independently compares all files in an
already restored host folder with the ZIP manifest, rejecting missing,
extra or modified bytes. Both tools are host-only and never write to
device Flash. CI includes positive and negative tests of both audits.
See [N2I-RESTORE-COMPATIBILITY.md](docs/N2I-RESTORE-COMPATIBILITY.md).

Any hardware upload, new partition activation, filesystem reformat or
legacy save conversion remains blocked until real ES3C28P testing,
full-chip backup and explicit migration approval.

## N2k: clean-install LittleFS + NVS, dual OTA (new hardware profile)

The new `partition-proposals/native-16mb-fresh-ota-littlefs.csv` is a
**clean-install** 16 MiB profile: 2 × 3 MiB OTA application slots and
9.875 MiB `userdata` LittleFS, alongside NVS and OTA metadata.
`tools/test_fresh_layout.py` validates the layout and rejects accidental
mixing with the legacy VFS; `tools/verify_partition_binary.py --profile fresh`
checks the actual compiled partition-table.bin. CI compiles this profile
**after** publishing the legacy-safe diagnostic build, never publishing
the experimental clean-install binary as flashable.

The pinned `joltwallet/littlefs` component and `main/native_storage.c`
implement an opt-in `CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM` startup
mount at `/data`. The code fails closed if the actual partition table
does not match the dual-OTA profile, never formats on failed mount,
and continues in diagnostic UI with the storage unavailable. A brand-new
blank LittleFS partition will therefore **not yet mount**: a separate,
explicitly user-authorized provisioning action will be required for
first-time formatting. `nvs` integration and persistence of native
Pip/Zoo saves will follow; nothing writes to new or old filesystems yet.

See [N2K-FRESH-STORAGE.md](docs/N2K-FRESH-STORAGE.md). No serial
migration, shrinking legacy FAT, or proprietary block filesystem is
required for **a genuinely fresh installation**. Existing users retain
their old MicroPython data until they explicitly elect a destructive
reinstall with suitable backup/recovery steps.


## N2R — Native Ryska interactive preview

The native Zoo now has **two** interactive screens: original Pip and
**Ryska**, the lynx. The second screen uses the ORIGINAL layered artwork
in zoo/animals/ryska/face.py, not a replacement placeholder. At CMake
configuration time native/tools/gen_ryska_frames.py runs on the build
host and turns 12 real Ryska poses into C command tables. Device firmware
runs zoo_core/ryska_art.c (pure C11 RGB565 software painter); no Python
interpreter, Pillow, PNG decoder or Python files run on ESP32-S3.

Ryska has a separate RAM pet_t, live hunger/play/affection interactions,
touch-to-stroke, feeding, play, short walking/jump animations and sleep
frame. The Zoo menu can open and return from Ryska without changing the
active Pip save or touching any other saved pet data.

**Important limitations:** Ryska persists a CRC-checked pet_t only when
the verified fresh-layout NVS profile is enabled. The default legacy
diagnostic firmware remains RAM-only. A missing trusted RTC means offline
elapsed time cannot be simulated. The complete Capigoshi Zoo lifecycle
and save migration are still pending. Display, touch speed and audio on ES3C28P
are not physically verified. The optional ES8311 Pip voice path is not
pretended to be Ryska audio. Do not treat this as a release ready to flash
without a backup and device verification.

See docs/N2R-RYSKA-NATIVE.md. Host CI checks frame generation,
renders all 12 poses and validates that exactly Pip and Ryska are
marked playable in the 14-pet catalogue.


## N2S — Isolated Ryska NVS persistence

Ryska now uses `medve_ryska/state_v1` with MGP1/CRC32 and the same
portable pet_t validation as Pip. Pip uses the separate
`medve_pip/state_v1` record. Neither backend overwrites an invalid
existing record, automatically erases flash, or writes on the legacy
diagnostic profile. The GUI has separate dirty/saved/error status, a
15-second batching checkpoint, five-minute heartbeat and an exit save
attempt. An unavailable or corrupt NVS profile runs RAM-only, without
destroying either character's stored record.

The CI host regression compiles both real ESP-IDF NVS wrappers against a
fake two-namespace driver to test isolation, corrupt CRC, read failures
and interrupted commits. This does not substitute for physical testing of
NVS across reboot on an actual ES3C28P.


## N2T — First-install LAB-ONLY binary set

The native GitHub Actions `native-build` job now publishes a separate
artifact `medvegoshi-es3c28p-FRESH-LAB-ONLY-UNTESTED` **only after**
successful fresh 16 MiB ESP-IDF compilation and exact binary partition
table inspection.

The package contains the three images at bootloader 0x0, partition table
0x8000 and OTA_0 app 0x20000, with per-file SHA256, source commit, target
chip, flash size, exact offsets and an explicit `automatic_flash_allowed:
false` machine-readable gate. It is intentionally not named
`FACTORY` and it is not consumed by MedveGosher as a native update.
The default legacy-layout diagnostic firmware remains in its own artifact.

To inspect the downloaded laboratory kit locally (without any flashing):

```bash
python3 native/tools/package_fresh_lab.py verify path/to/extracted/kit
```

See `native/docs/N2T-FRESH-LAB-KIT.md`. A full-flash backup, user-approved
fresh installation and verified device testing remain prerequisites for
an actual one-click installation workflow.


## N2U — Original game landscape and ES3C28P top drawer

Pip and Ryska now share a native `game_scene.c` landscape renderer based
on the **original six `desenho.py` color palettes and `ceu/chao` geometry**.
The 240px source scene is adapted to the game's 220x176 canvas;
background pixels are composed only where the native character art is
transparent. Each app caches a background image in PSRAM, refreshed at
most every 400ms. No extra redraw of animal sprites occurs on an
unchanged Ryska frame.

Each game now has the 272px top drawer with manual pull-down, a
non-overlapping `...` handle, `В игру`, `Мои зверята`, `Домой`
and manual `Раньше/Дальше` buttons for the six visual phases.
The game renderer pauses while the drawer is visible or moving; native
LVGL animates only the overlay. Leaving from the drawer invokes the
same pet-specific save checkpoint as the existing Back button.
Unported Wi-Fi/sound/clock/reset actions are visibly disabled; there
is NO trusted RTC and no automatic weather retrieval. Scene selection
is not yet persisted.

This is source-based scenery and a working LVGL drawer, **not a full
MicroPython UI port**; physical touch/swipe/FPS/color tests on the
ES3C28P are still required. See `docs/N2U-NATIVE-SCENE-DRAWER.md`.

## N2V — Native needs HUD

Pip and Ryska now share four compact LVGL needs gauges with the
original MicroPython tray color palette. Values are read **directly**
from the C pet model and update only on change. The original source
had hunger, fun, energy and health. Current native `pet_t` does not
have health, so its fourth gauge accurately shows **love (Ласка)**
rather than fabricating a health meter. The action buttons have been
moved below the tray without overlapping it. A pure C host regression
tests clamping, invalid input and read-only state. See
`docs/N2V-GAME-HUD.md`.

## N2W — Original neural brain is a separate migration

The full original Companion SNN is **not running in Native yet**.
Source modules `companion/snn.py`, `nucleo.py`, `learn.py` and
`cerebro.py` describe the original integer LIF/ STDP/R-STDP engine
and learned behavioral decisions. Its learning state lives in separate
`brain.bin` and backup `brain.bak`, not in the native MGP1 pet
snapshot. A numerical C port, deterministic Python/C equivalence
tests, dedicated persistent brain state and recovery validation are
required before activation. See `docs/N2W-SNN-PORT-PLAN.md`.


## N2X — First real C kernel of the original Companion brain

`native/components/snn_core/snn_kernel.c` now ports the **ten real
integer hot loops** from `companion/nucleo.py`: LIF hidden/output
spikes, weighted inputs, STDP potentiation/depression, normalization,
trace recency, eligibility and decay. An executable host differential
test calls the actual Python source and the actual production C file
with identical deterministic states, and checks exact outputs plus
the C constants against `companion/config.py`.

This is a numerical-port building block, **NOT** yet an active
autonomous pet or a migrated learned `brain.bin`. It performs no
flash writes, runs no neural worker and does not change original
MicroPython pets. Full behavior and persistent learnable state remain
separate milestones; see `docs/N2W-SNN-PORT-PLAN.md`.

## N2Y — Original recurrent SNN tick in C

The native `snn_core` now contains both `snn_kernel.c` and
`snn_runtime.c`. The latter implements the original
`companion/snn.py::Rede.passo` ordering: 107→96 input currents,
one-tick delayed hidden CSR recurrence, excitatory hidden→output
current, lateral inhibition from previous outputs, 1024-slot
noise indexing, and LIF spike/refractory updates.

A new differential test invokes the **original** Python
`Rede.passo()` and C on identical seeded 360-tick streams and
compares neuron state, synaptic spike ordering, output masks and
current buffers. This is only the numerical network runtime; neural
initialisation, the original 107-channel encoder, STDP/R-STDP
orchestration, action selection and safely migrated brain saves
remain to be implemented and enabled.

## N2Z — Native sensory encoder, parity-tested against Python

`native/components/snn_core/snn_encoder.c` now implements all
20 original input groups (107 neurons) from `companion/encoder.py`:
population-coded sensors, eight circular time neurons, per-event
three-tick spike bursts, seven drive groups, previous-action bits,
weather and temperature. Each 50ms spike draw takes a caller-
provided 8-bit RNG callback in the **same order** as the original.
The C module has no Python runtime, heap, I/O or ESP-IDF dependencies.

A new differential test invokes the **real** Python Codificador and
compiled production C with identical readings and RNG streams.
Successful tests do not mean the brain is active in either pet:
actual sensor acquisition, seeded network initialisation,
learning, action choice and independent persistent weights
remain pending. See `docs/N2W-SNN-PORT-PLAN.md`.

## N3A — Companion neural STDP / R-STDP in native C

`native/components/snn_core/snn_learning.c` adds the original
learning rules from `companion/learn.py` to the already ported
107-input, 96-hidden-neuron network. It handles spike timing,
reward-modulated eligibility, delayed rewards and punishments,
homeostatic thresholds and daily forgetting. All buffers are
caller owned; no new Flash writes or model activation occur.

A host parity test compares the *production Python*
`Rede` + `Aprendizado` against the production C network and
learning code across multiple coupled 50ms simulations, including
the internal learning arrays and reward updates. Neural decisions,
the full 100-action behavior catalogue and per-pet learned-brain
save compatibility are still separate milestones.

## N3B — Original Python brain.bin compatibility and per-pet file store

`snn_core/brain_codec.c` parses/encodes the source
`companion/placa.py` CAPB v1 structure in C: exact 52,402 bytes,
eight original saved arrays and CRC32. `brain_store.c`
maintains independent `brain.bin` and `brain.bak` within the
dedicated Pip/Ryska directories; staged writes are verified
before being published, and invalid prior records are never
overwritten. An ESP-IDF adapter requires verified fresh
LittleFS and explicit permission for any write/directory creation.

Host CI creates **real** Python-produced brain files,
roundtrips them through the production C codec, and verifies
a C-saved file can be read by the original Python
`companion.placa.carregar()`. Tests inject partial temp
records, CRC corruption and legacy partition gate failure.
The module is NOT called at game startup: user saves remain
untouched, the actual 100-action brain is not scheduled in
Pip/Ryska, and real ESP32 hardware power-failure behavior
still needs testing. See `docs/N2W-SNN-PORT-PLAN.md`.

## N3C — Original 100-action decision policy in C

The portable `snn_core/snn_actions.c` now evaluates the entire
original 100-action catalogue, cooldowns, context preconditions,
energy-cost gate, duration/lock rules, and SNN output-spike
selection, including exact tie-breaking against output voltage.
A build-host Python generator compiles the original
`companion/actions.py` table into immutable native C
data. CI compares the actual source Python policy with
the actual C code on hundreds of contexts and execution
sequences.

**Not yet active in games:** the remaining `Cerebro`
orchestrator and real sensor/action mappings. This step
does not overwrite Pip/Ryska saves or start neural tasks.


## N3D — Native C time habits and reward attribution

The portable snn_core includes the original 72-cell time-habit
learning and reward policy from companion/relogio.py and
companion/reward.py. A Python-vs-C differential test covers
interpolated time currents, timed credit for rewards and punishments,
habituation, delayed touch/audio penalties, and daily forgetting.
No new Flash I/O or autonomous pet task is introduced. These
components await the complete Cerebro coordinator and hardware QA.


## N3E — Original full one-second neural coordinator in native C

snn_drives.c now ports the original seven x10 needs and
weather-dependent aging, while snn_cerebro.c connects all previously
ported original modules into one source-order Cerebro.segundo()
iteration: maintenance, event rewards, sleep/locks, condition masks,
20 neural ticks, STDP, action selection and rewards/learning.
Every buffer and random sample is supplied explicitly. Host CI
compares original Python behavior and the full native coordinator.

This does **not** make neural behavior available from the UI.
A hardware-specific sensor adapter, safe first-use brain init,
explicit activation, nonblocking scheduling and animation mapping
are still necessary. The module does not write Flash or import
existing brains behind the user's back.


## N3F1 — Original seed-derived neural birth blueprint and PSRAM owner

Native now supports an actual 100-action Cerebro in one aligned,
caller-allocated state block using `snn_owner.c`. The real
ESP32-S3 allocator (`snn_psram.c`) requests **PSRAM only**
(`MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT`) and rejects absent or
insufficient PSRAM instead of falling back to internal DRAM.

Existing `brain.bin` files alone lack source-generated recurrent
connections, original birth synapses and initial noise. The
build-host `gen_snn_birth.py` creates a CRC-checked MBI1
birth blueprint for any supported seed directly from the
original Python `Rede(seed)`. Only after rebuilding this
exact topology can a matching CAPB `brain.bin` overlay its
learned fields and be re-exported byte-for-byte.

Host tests build the production C owner and the real ESP-IDF
PSRAM wrapper, compare restored/snapshotted brains to
genuine Python files for two different seeds, inject bad
CRC/CSR/seed and simulate out-of-PSRAM failure. Neither
initialization nor I/O is called automatically on board startup.

**Not yet complete:** automatic first-use initialization on device,
user-approved file import, a nonblocking neural task,
physical sensors and mapping chosen actions to original animations.
See `docs/N2W-SNN-PORT-PLAN.md`.


### Existing trained MicroPython pets: important compatibility guard

CPython and MicroPython may have different seed-to-random-state
algorithms. A matching numeric seed and CRC-valid CAPB
`brain.bin` are NOT sufficient to prove the recurrent neural
network is identical. The new `medve_snn_owner_restore` API
therefore requires explicit provenance confirmation before
importing any learned weights. The optional helper
`companion/export_birth.py` exports the ORIGINAL live
MicroPython neural birth weights and hidden CSR topology into
a non-overwriting MBI1 file, without altering pet saves.
Nothing is imported or activated automatically. See
`native/docs/N2W-SNN-PORT-PLAN.md`.

## N3F2 — Optional neuro shadow worker (NOT autonomous gameplay)

A manually enabled, **unarchived** `CONFIG_MEDVE_NATIVE_SNN_LAB=y`
build adds a low-priority FreeRTOS neural task. The only reader
of the FT6336 touch controller remains the existing LVGL UI:
it sends physical contacts and owner button events into a
bounded queue. The brain returns actions over a separate queue.
All 100 action-to-movement/Russian-speech/sound identities are
generated from the source `companion/expressao.py` and appear
as diagnostic text only. An overfull queue, neural error or
over-budget tick disables the shadow brain.

At start it uses a newly generated, **fresh seed=1** MBI1
birth in PSRAM, never a user's `brain.bin`. It never controls
the Pip/Ryska faces, never plays a neural sound, and never
writes pet or brain saves. It does NOT pretend that an RTC,
battery sensor, microphone, IMU or weather service is present:
diagnostics explicitly label their laboratory stand-ins
(uptime clock and neutral placeholder readings).
The default/shipping Kconfig has this option **OFF**.
See `native/docs/N2W-SNN-PORT-PLAN.md` for lab limitations
and hardware acceptance criteria.


## N3F3 — Manual neural action previews and on-board performance telemetry

The opt-in FreeRTOS shadow-brain diagnostic now reports worker
compute time, rolling mean/P95/worst across 32 samples, 750ms
deadline violations, PSRAM free/largest-block and worker stack
margin. These are measurements available WHEN TESTED on
ES3C28P, not confirmed hardware measurements yet.

The original 100 action-to-expression tuples route to
**manual-only**, time-limited visual previews on Pip or
Ryska using the native Pip moods/Ryska poses. This is a
documented approximation to the original `Vida` animations
and does not touch `pet_t` or pet NVS. A separate button
can enqueue one original-source-identified sound using the
existing Pip voice service **only** when optional audio is
compiled and the user explicitly presses it. Unknown sounds
remain silent. There is NO autonomous audio or animation,
no brain-file import and no SNN activation in normal firmware.
