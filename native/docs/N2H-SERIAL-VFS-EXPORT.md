# N2h — Read-only MicroPython VFS export over serial

**Status: prototype, Linux-host CI verified only. No physical ESP32 has been
tested. No automatic flashing, repartitioning or filesystem migration.**

## Why this exists

N2g can package, verify and restore files already exported from the legacy
MicroPython FAT/VFS, but did not collect files from a device. N2h closes that
gap with two independent, small host/board modules:

- `native/tools/micropython_vfs_agent.py` is a read-only MicroPython
  script. It runs **in RAM through raw REPL** and is *not* installed into
  the onboard VFS. It enumerates the requested mounted directory via
  `uos.ilistdir`, opens files with `rb` and sends hex-encoded file
  chunks and original-device SHA256 digests over serial stdout.
- `native/tools/micropython_vfs_export.py` uses pyserial to invoke that
  agent, validates every path, byte count and original-device hash,
  creates a private host staging directory and calls N2g's existing
  `vfs_bundle.pack` to produce a verified ZIP. On any incomplete or
  malformed transfer the archive is **not published**.

The protocol is `MVFS1`: a handshake, directory records, file metadata,
up to 256-byte content chunks, SHA256 per file, and a final count and
logical byte total. Names are UTF-8 encoded as hex; binary content is
hex-encoded, not decoded as Unicode.

## Requirements

- A working legacy **MicroPython raw REPL** exposed through a serial port.
  MicroPython `uos.ilistdir` and `uhashlib.sha256`/`ubinascii.hexlify`
  or their compatible module equivalents.
- Python 3 on the host plus `pyserial` (`python -m pip install pyserial`).
  The offline N2g ZIP tooling itself has no third-party dependency.
- Access to the correct port and knowledge of the actual FAT/VFS mount
  path on this firmware. The default `--device-root /` is not guaranteed
  to be the 14 MiB FAT mount on every board.
- **A complete chip-level backup is still mandatory.** This file-level
  export is not a substitute for the original 16 MiB image.

## Example

```bash
python3 native/tools/micropython_vfs_export.py \
    --port /dev/ttyUSB0 --baud 115200 --device-root / \
    medve-vfs-export.zip

python3 native/tools/vfs_bundle.py verify medve-vfs-export.zip
python3 native/tools/vfs_bundle.py restore medve-vfs-export.zip restored-vfs/
```

On Windows replace the port with the actual COM name such as `COM7`.
The host refuses to overwrite a previously existing ZIP or restore
directory. SHA256 is checked on the incoming stream and again when
building the archive.

**The legacy app is interrupted** while raw REPL is active. The
exporter does not write to the device or reboot it automatically, but
the original application may need a normal restart afterward. Do not
initiate an export during an application save or while another
process uses the same UART. For devices with an unreachable or disabled
raw REPL, this tool cannot perform a backup.

## Limits and safety restrictions

1. **Read-only**: agent uses `os.ilistdir`, `os.stat`, `open(...,'rb')`,
   SHA256 and serial output. It does not import a flash writer,
   execute filesystem writes or update boot scripts.
2. **Bounded transfer**: maximum logical file data 14 MiB, 100000 entries,
   maximum UTF-8 relative path 1024 bytes, 256-byte per-message chunks.
   Large transfers over 115200 baud may be slow. The UART framing needs
   physical throughput tests.
3. **Snapshot consistency**: changes to files during transfer can produce
   mismatched lengths or hashes. A full export cannot guarantee an atomic
   filesystem snapshot if another task modifies files. Stop applications
   that write VFS and compare the exported inventory with the original
   root listing before approving migration.
4. **Unsupported filesystems**: symlinks, special files, inaccessible
   directories, and nonstandard `ilistdir` entry types cause failure,
   not silent skipping. Board revisions may expose multiple mounts.
5. **No import onto device**: restoration is strictly to a new **host**
   directory. Hardware filesystem rebuild, file upload, old-save
   conversion, and the proposed 128 KiB partition cutover remain behind
   the N2f migration gate.
6. **Confidentiality**: a VFS backup may contain passwords, tokens,
   device IDs, messages and save data. Store the ZIP offline and
   restrict access. No cloud upload is required.
7. **Recovery after failure**: the tool attempts to return from raw REPL
   even when transmission fails; unplug/restart the device manually
   if its UART does not return to normal. Partial host staging files
   are discarded.

## Tests

`native/tools/test_micropython_vfs_export.py` executes the same agent
logic with an emulated MicroPython `ilistdir` on a host filesystem, then
feeds the actual protocol into the host parser and validates that N2g's
manifest ZIP restores byte-identical files. It also tests truncated,
duplicated, binary, Unicode, path-traversal and checksum-invalid streams.

**No physical timing, full-device enumeration, raw REPL compatibility or
UART error recovery has been verified yet.** The next step is a
sacrificial hardware integration test, not permission to repartition.

## N2h+ double-pass consistency and raw REPL cleanup

The host now performs **two independent complete read-only passes** through the selected MicroPython VFS. Each pass independently checks the device SHA256 for every file and inventories all paths, directory/file types, sizes, and hashes. The ZIP is published **only if both inventories match exactly**; disagreement or an interrupted second pass fails with no published backup. The double pass catches data changing between exports, but does not guarantee a single atomic snapshot if a file changes twice and returns to identical bytes. Stop all app writers before export.

`--device-root` is now **mandatory**. Operators must explicitly identify the FAT mount and should avoid reading general root mounts that are not part of the old save VFS. Raw REPL exit (CTRL-C and CTRL-B) is attempted after timeout, device exception, or malformed record. It does not reboot the board or restart the app automatically. Tests exercise successful/failed raw REPL sessions through a fake serial transport and verify that cleanup control bytes are sent. Serial hardware behavior is still unverified.
