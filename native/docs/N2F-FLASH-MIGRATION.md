# N2f — Storage and partition migration gate

**Status: design proposal / NOT DEPLOYABLE.** The active partition map
remains `native/partitions.csv`. No new store is mounted and the firmware
does not write or erase either the legacy VFS or the proposed native region.

## Current 16 MiB layout

| Region | Offset | Length | Last byte |
|---|---:|---:|---:|
| NVS | `0x9000` | `0x6000` | `0xEFFF` |
| PHY | `0xF000` | `0x1000` | `0xFFFF` |
| Factory app | `0x10000` | `0x1F0000` | `0x1FFFFF` |
| Legacy MicroPython VFS | `0x200000` | `0xE00000` | `0xFFFFFF` |

There is **zero unused flash capacity** above the legacy VFS. Reserving
any new native partition takes space currently assigned to the legacy
filesystem. Moving partition boundaries without a supported file-level
migration risks losing all existing pets, user data and settings.

## Proposed post-migration map

See [native-16mb-post-migration.csv](../partition-proposals/native-16mb-post-migration.csv).
The factory app stays at 0x10000..0x1FFFFF. The legacy VFS start stays at
0x200000 but its length would decrease by **128 KiB** to `0xDE0000`,
ending at `0xFDFFFF`. The new `native_store` data partition would occupy
`0xFE0000..0xFFFFFF` (128 KiB, subtype `0x40`). The first **two
separate 4-KiB erase sectors** would store Pip A/B slots at relative
offsets `0x0` and `0x1000`; rest is reserved for Zoo/CatWalk or future
wear-leveling design. The two 4-KiB sectors are the actual atomic erase
domains, **not two 256-byte regions in one erase sector**.

This CSV is an explicit proposal, *not* referenced by CMake or ESP-IDF
sdkconfig. Changing it into an active partition table is forbidden without
a migration tool and device-specific validation.

## Gate before any writable hardware backend

1. Produce a complete **16 MiB readback** before changing bootloader,
   partition table or factory app. Verify its SHA256 and preserve an
   independently stored copy.
2. Export the legacy VFS through the old MicroPython firmware **at file
   level** using a suitable driver. Do not assume its current on-flash
   filesystem can be truncated and remain mountable.
3. Validate a manifest of every exported file, its bytes, path, size and
   digest. Test complete file-level restoration into a new filesystem,
   explicitly accounting for migration/free-space requirements.
4. Save/restore Zoo, Pip, weather, connectivity and user settings
   individually; provide an import report and deterministic rollback.
5. On a sacrificial ES3C28P with no important saved data, verify new
   table, flash readback, both independent 4-KiB erase sectors,
   brownout recovery, and 1000+ alternating journal writes.
6. Establish two recovery modes: original full 16 MiB backup restore
   **and** file-level VFS import into the new 0xDE0000 filesystem.
7. Only then enable a **separately gated** ESP-IDF partition backend,
   explicitly checking the partition label, offset, size, type and
   subtype. Default firmware must remain entirely read-only.

## Scope of current N2f code

- `pip_store.h/.c`: portable I/O contracts; read, two-phase write,
  full record readback, terminal commit marker and recovery.
- `test_pip_store.c`: 4-KiB erase simulation, NOR programming bits
  (only 1→0), failure after each erase/write byte, CRC validation,
  rejection and fallback.
- `pip_save` and `pip_slots` remain the canonical state encoding and
  two-record journal logic.
- There is **no** actual `esp_partition_write`,
  `esp_partition_erase_range`, NVS write, filesystem mount, or flash
  partition switch in this stage. Design the production ESP-IDF adapter
  only after confirming the hardware flash behavior and the migration
  procedure.

> A successful simulation does not establish hardware power-loss
> resilience. Flash encryption/secure boot settings, erase granularity,
> startup state and alignment must be assessed separately.
