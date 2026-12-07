# N3F4 — ES3C28P hardware acceptance protocol (N3F3 shadow LAB)

Status: **NOT YET HARDWARE TESTED**. This document is a reproducible bench procedure, not a claim of measurements. Target: LCDWIKI ES3C28P (ESP32-S3, 16 MiB flash, 8 MiB PSRAM, ILI9341 240x320, FT6336, ES8311).

## Safety and preparation

1. Preserve a full flash backup (including partition table, NVS, and existing pet saves) before flashing. Record board revision, ESP-IDF revision, binary SHA256, Git commit, sdkconfig, and partition table.
2. Never provision/format existing LittleFS or overwrite existing NVS. Use a disposable device or a verified backup and a compatible OTA path.
3. Confirm **default** `CONFIG_MEDVE_NATIVE_SNN_LAB=n` and audio OFF; boot, visit Pip and Ryska, reboot, and verify both save records survive unchanged.
4. For LAB, build a **separate** explicitly selected configuration with `CONFIG_MEDVE_NATIVE_SNN_LAB=y`. Keep audio OFF for the first pass. Do not enable autonomous pet actions or learned-brain persistence.

## Test matrix (record PASS/FAIL and evidence for each)

| Case | Procedure | Required observation |
| --- | --- | --- |
| Boot / memory | Cold boot; open Diagnostics before enabling LAB | No implicit SNN allocation or startup in default firmware; record free PSRAM and largest block |
| Explicit activation | Press LAB start once | LAB starts only after explicit action; record SNN allocation, free PSRAM, largest block, worker stack high-water mark |
| Timing | Run LAB for >= 10 minutes; sample telemetry at 1-minute intervals | Record mean/P95/worst microseconds, missed 750 ms budgets, sample count; any budget miss is a FAIL and LAB must stop |
| Touch | While LAB runs, repeatedly tap, drag, hold, and release FT6336 | No stuck press, missed owner interactions, second I2C reader, or unexpected pet stat mutation |
| UI / 240x320 | Open Diagnostics; scroll to every LAB button and the end of long Russian telemetry | No clipping of buttons, overlapping HUD/curtain, unreadable labels, or missing navigation |
| Preview | Explicitly preview one fresh decision on Pip, then Ryska | Native screen opens; returns to Diagnostics; preview expires; owner touch overrides; no permanent pet state changes |
| Replay protection | Double tap preview, wait > 5 seconds, try again | Replay/cooldown and stale decisions are rejected; no automatic audio |
| Pause and resume | Pause during queued input, wait, resume; repeat 20 times | No pre-pause command executed after resume, no stale preview, no queue overflow, no deadlock |
| Queue overload | Under a disposable LAB build, stress owner events while neural second runs | Overflow fails closed and stops LAB; no corruption of owner game state |
| NVS isolation | Record Pip/Ryska saves before/after 30 minutes LAB and after reboot | Existing save records unchanged except normal explicit gameplay events |
| Audio (separate) | Only with explicit audio-enabled LAB build, click sound preview | No sound without direct click; unknown voices silent; no worker-side I2S calls |
| Failure recovery | Trigger documented LAB failure on disposable device, then reboot | Default pet UI remains usable; no automatic LAB restart; no flash writes by worker |

## Evidence capture template

- Date/time; operator; board revision; board serial identifier (local log only):
- Git SHA; CI URL; firmware SHA256; ESP-IDF and toolchain versions:
- Partition table / NVS backup location and checksum:
- Config flags: SNN_LAB / PIP_AUDIO / FRESH_PROVISIONING:
- Free PSRAM before/after, largest block before/after, SNN bytes:
- Stack high-water minimum (bytes), sample count:
- Mean/P95/worst SNN time (microseconds), >750 ms misses:
- LVGL perceived latency (method and measured values), touch OK/errors:
- Pip preview / Ryska preview / return / curtain / HUD / Russian text:
- Pause-resume cycles, queue saturation, NVS comparison:
- Audio explicitly enabled? Result:
- PASS / FAIL / BLOCKED; exact logs, screenshots, reproduction steps:

## Sensor provenance and availability (N3F4 baseline)

| Input | Current source | Real physical measurement? | Autonomous-use gate |
| --- | --- | --- | --- |
| Touch contacts | FT6336 via existing LVGL input callback | Yes, subject to physical validation | Only after tested |
| Monotonic time | ESP uptime | Yes (elapsed time), **not** wall clock | Cannot infer hour/day/week |
| Wall clock / RTC | No validated source | No | Unavailable |
| Battery level / power | Synthetic LAB value | **No** | Unavailable; never display as measured percent |
| IMU / movement | No validated driver | No | Unavailable |
| Microphone / sound environment | No validated acquisition | No | Unavailable |
| Weather | No validated source | No | Unavailable |

Fail-closed rule for future autonomous adapter: each sample field must carry explicit availability/provenance, and unavailable inputs must not be interpreted as physical zero or an invented nominal value. The existing LAB surrogate encoder is **not** approved as an autonomous adapter.

## Release gate

N3F4 cannot be called hardware-validated until evidence above is attached from an actual ES3C28P. Green host parity and ESP-IDF CI compilation are separate evidence classes. Keep shadow LAB opt-in, audio opt-in, Flash persistence OFF, and autonomous pet control OFF until acceptance.
