# N2i — Restore verification and legacy save compatibility gate

**Status: offline host tooling; no ESP32 write or migration performed.**

The preceding stages provide a read-only MicroPython serial file exporter
(N2h) and independently verified host ZIP archive (N2g). N2i adds two
distinct, intentionally conservative reports:

1. `native/tools/vfs_compat_report.py` verifies the archive, reads its
   inventory, and classifies likely Pip, Zoo, CatWalk and settings files
   by **filename only**. All files remain marked `manual_review`.
   No format conversion is attempted. The JSON report records file
   lengths and SHA256, not the contents of passwords, Wi-Fi credentials,
   saved pets or private messages. It always says
   `"migration_approved": false`.
2. `native/tools/vfs_restore_audit.py` independently scans an existing
   restored host directory. It compares all relative paths, types,
   sizes and SHA256 against the verified archive and reports files that
   are missing, extra or changed. It never writes to the directory.
   A successful file-by-file audit does **not** approve hardware flashing.

## Offline commands

```bash
python3 native/tools/vfs_bundle.py verify medve-vfs-export.zip
python3 native/tools/vfs_compat_report.py medve-vfs-export.zip --out compat-report.json
python3 native/tools/vfs_bundle.py restore medve-vfs-export.zip restored-vfs/
python3 native/tools/vfs_restore_audit.py medve-vfs-export.zip restored-vfs/
```

The report command refuses to overwrite an existing JSON file. The
restoration command refuses to overwrite an existing destination.
The audit program exits nonzero when a file is missing, extra, or its
size/hash/type differs.

## Compatibility decisions still required

| Data | Current evidence | N2i status |
|---|---|---|
| Pip upstream C engine | MGP1 is a versioned *native* binary snapshot, not automatically a MicroPython save | Manual mapping required |
| Zoo pets / save files | Existing exported VFS files may include Zoo-specific formats | Unsupported migration until formats identified |
| CatWalk | The imported project has its own integration/licensing restrictions | Manual inventory, no assumed save import |
| Settings | May contain Wi-Fi credentials, tokens and board-specific settings | Retain privately, never auto-import blindly |
| Unknown files | No trustworthy schema inferred from name or extension | Preserve byte-for-byte, require explicit review |

Compatibility cannot be proven from directory naming conventions.
Before implementing a converter, inspect the **actual source version**
and real sample save (with secrets removed); create schema-specific
roundtrip tests; and require that each original file is preserved
unaltered. An unrecognised format must produce a review result, never
a silently "successful" conversion.

## Physical restoration gate

There is no physical ES3C28P available in the automated CI. Before
changing the active 16-MiB partition table, require:

1. Full independent 16-MiB backup (and a tested recovery procedure).
2. Original MicroPython firmware file-list comparison with N2h double-pass
   export, including hidden files and mounts.
3. Verified host archive, compatibility report, clean host restore, and
   successful host restore audit.
4. An **independent spare device** using the proposed layout; restore
   files using the correctly mounted target filesystem, then read all
   files back and run the same SHA256 inventory audit.
5. Tests for low-space, incomplete transfer, corrupt media, reset during
   upload, and recovery to the old firmware.
6. Only after explicit user approval: allow any writer or partition
   migration code. None is added by N2i.

**No physical Flash, user data or active partition map is modified by
N2i.** The offline report is not a restore image and must not be flashed
to the device.
