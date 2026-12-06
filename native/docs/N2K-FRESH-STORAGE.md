# MedveGoshi Native — new-install storage profile (N2k)

**Decision: LittleFS + NVS, not an invented filesystem.**

This is a **fresh-install target** for ES3C28P (16 MiB flash, 8 MiB
PSRAM) only. It is not a migration procedure. We retain the legacy-safe
default `native/partitions.csv` unchanged, and do **not** make this profile
the default output of GitHub Actions.

## Flash layout

| Region | Offset | Size | Purpose |
|---|---:|---:|---|
| Bootloader/partition metadata | ESP-IDF defaults below 0x9000 | <36 KiB | Boot |
| `nvs` | `0x9000` | 24 KiB | Tiny settings, selected pet, preferences, credentials (where appropriate) |
| `otadata` | `0xF000` | 8 KiB | OTA boot selection / rollback metadata |
| `phy_init` | `0x11000` | 4 KiB | PHY calibration |
| `ota_0` | `0x20000` | 3 MiB | ESP-IDF application slot A |
| `ota_1` | `0x320000` | 3 MiB | ESP-IDF application slot B |
| `userdata` | `0x620000` | **9.875 MiB** | LittleFS file storage until end of flash |

Total: 16 MiB. Source: `native/partition-proposals/native-16mb-fresh-ota-littlefs.csv`.
App slot starts at 64-KiB aligned boundaries; data sectors remain 4-KiB
aligned. Each application slot is **3 MiB**: both must fit firmware and
retained assets. ESP-IDF does **not** require a factory app slot when
starting from blank OTA metadata; the initial flashed application must be
written to **`ota_0` at 0x20000**, **not** 0x10000. This requires a
future explicitly chosen factory-install flashing profile; the existing
MedveGosher firmware ZIP is **not** compatible with this layout.

## Intended logical layout

```text
LittleFS /data   (partition label userdata)
  /pets/
    pip/         state.mgp1 (or versioned native snapshot)
    zoo/<id>/    independent animal files and optional assets
    catwalk/     isolated app state
  /assets/       installable sprites, sounds, themes
  /cache/        expendable, rebuildable cache
  /export/       optional **user-requested** backups
NVS nvs:
  medve_sys      selected app/pet, UI settings, schema version
  medve_pip      small counters/last-state keys when appropriate
```

These directories are a **logical proposal**, not already provisioned
by the current firmware. Actual filenames must be made collision-safe
and sanitized by app ID before being enabled. Apps must not walk outside
their assigned path. Reserve space for garbage collection and ensure
regular state saves are atomic (temporary file + sync + rename, plus
version and CRC). For a single 151-byte state, NVS may be preferable;
bulk sprites, sounds, and structured Zoo/other files use LittleFS.

## Safety and mount policy

1. **Never format on mount error.** Always use
   `format_if_mount_failed=false`; surface a read-only error/recovery
   screen instead of deleting state.
2. **No automatic migration.** Clean installation is an explicit user
   action which can erase the old VFS. Before destructive install, offer
   optional full-chip backup of an existing device. New blank device
   users need no serial VFS migration whatsoever.
3. **No hidden app writes.** Only enable write access after the actual
   compiled partition map matches the fresh profile and storage
   initialization succeeds. Changes to `partitions.csv` must not happen
   silently.
4. **Preserve OTA rollback.** Do not reuse the second 3 MiB app slot for
   data. Show firmware size against the 3 MiB slot in CI.
5. The old N2f two-sector writer, the experimental `native_store`
   partition and the N2g–N2i serial migration utilities are **not
   mandatory infrastructure** for the clean-install profile. They
   should remain disconnected from the normal gameplay path, pending
   archival/refactoring.
6. LittleFS itself is an upstream-maintained filesystem (ESP-IDF
   integration `joltwallet/littlefs`), not a new block-level storage
   implementation to maintain ourselves. Select a pinned component
   version and test mount, rename atomicity, low-space and brownouts
   on hardware before enabling user saves.

## Current implementation boundary

The CSV is a **validated, non-active design profile**. The static
checker `native/tools/check_fresh_layout.py` validates arithmetic,
alignment, non-overlap, two OTA slots and that the legacy-safe default
partition map remains unchanged. It does **not** authorize flashing.

Native integration now includes the pinned LittleFS component,
`CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM` and a guarded mount attempt
during boot in that configuration. CI has a separate final build step
that temporarily replaces the partition-table CSV **inside the CI
workspace only**, checks the actual binary against this profile and
checks the 3 MiB firmware size limit. The regular legacy-safe image is
archived before that step; no clean-install binary is archived or flashed.

Still pending: explicit first-boot formatting of genuinely blank Flash,
NVS-backed pet state, isolation of app files, and hardware tests. The
new profile is not yet a supported installation method. Do not mix this with existing MicroPython
upgrade/recovery installers.
