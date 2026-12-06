# N2g — File-level migration package (offline, no flashing)

**Status: host tooling and CI tests only. Not a complete ESP32 migrator.**

The legacy MedveGoshi firmware currently allocates `0x200000..0xFFFFFF`
to a 14-MiB FAT/VFS region. The proposed native layout would shorten it by
128 KiB. A raw dump of that partition **is not equivalent to a directory
of individual files**. Simply reducing the partition size or copying
clusters is prohibited: FAT metadata and cluster allocations may remain in
the last 128 KiB even if the corresponding data bytes appear erased.

## Required inputs and prerequisites

1. A verified 16-MiB chip-wide backup with recorded SHA256, preserved
   independently and physically recoverable.
2. **File-level export using the still-working original firmware,**
   with files copied into a directory on the host. This repository does
   not currently offer a validated MicroPython-specific serial VFS
   exporter for every supported ES3C28P firmware revision. The transfer
   mechanism and file completeness must be confirmed for each revision.
3. Free host storage for the export, archive, restored directory and
   the complete backup; no original media overwritten.
4. An explicit inventory of all necessary files and user-owned paths.
   Hidden files, binary data, Unicode paths and empty directories must be
   included. Treat passwords/tokens in exported config files as secrets.

## Available host-only workflow

Run on a desktop computer with Python 3; no ESP32 connection is opened:

```bash
python3 native/tools/audit_legacy_flash.py backup-16mb.bin
python3 native/tools/vfs_bundle.py pack old-vfs-export/ medve-vfs-export.zip
python3 native/tools/vfs_bundle.py verify medve-vfs-export.zip
python3 native/tools/vfs_bundle.py restore medve-vfs-export.zip verified-copy/
```

- `pack` refuses a preexisting archive and rejects symlinks/device nodes.
  It creates a self-contained ZIP with a versioned canonical UTF-8 JSON
  manifest: relative file paths, SHA256 per file, length per file and
  total byte count. The packer itself verifies its output before
  publishing it. A maximum of 14 MiB logical file data is enforced.
- `verify` does not trust ZIP filenames, blindly extract members, or
  assume CRC32 is adequate: it verifies manifest identity, schema,
  duplicate/missing/unlisted entries, prohibited paths, sizes and
  SHA256 of decompressed bytes in bounded streaming chunks.
- `restore` refuses an existing destination, verifies the complete
  archive *before writing*, reconstructs files in a private staging
  directory, compares against the manifest and moves the staged tree
  into the final **previously absent** destination.
- All commands operate on **host files only**, do not connect to a
  serial port, do not flash an ESP32, and cannot change the ESP32
  partition table or onboard FAT/VFS.

Do not share the export bundle publicly: it may contain Wi-Fi secrets,
API keys, private messages or unique device identifiers.

## Restoration / cutover gate

A restored host directory matching a manifest is **necessary but not
sufficient** for safe ESP32 migration. Before any physical rollout:

1. Verify the complete 16-MiB backup from two independent reads if
   possible; test restoring that image on a spare device.
2. Compare the host-exported file list against the running legacy
   filesystem listing: exact paths, directory metadata where meaningful,
   sizes and hashes. Verify the export method does not silently skip
   inaccessible files.
3. Check available capacity on the target rebuilt FAT filesystem.
   Format and populate a **spare/test device** with the proposed layout.
   Validate the target's actual FAT implementation, wear leveling,
   mount settings, path encodings and full file-level restore.
4. Test Pip, Zoo, other pet saves and user settings in the old firmware
   and after import, with explicit version-conversion logic where
   required. MGP1 is **not** legacy JSON.
5. Exercise cold boots, abrupt power loss, low space, and corrupted
   archive handling on physical hardware.
6. Only after user approval may a separate migration tool modify
   `partitions.csv`. No such write tool exists in N2g. The active map
   retains the full 14-MiB legacy VFS.

## Limits

This pipeline cannot determine filesystem completeness solely from a
raw 16-MiB flash dump. The ZIP file is an intermediate transport
package and **must not** be flashed as a partition image.
ZIP timestamps, Unix permission bits, hard links and filesystem
allocation maps are not preserved; file content and directory hierarchy
are preserved. Symlinks and special files are intentionally unsupported
to prevent host escape or accidental disclosure. Host access to the
exported folder should be restricted and temporary copies securely
managed according to local policy.
