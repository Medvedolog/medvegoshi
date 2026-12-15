"""Portable Windows host operations for the MedveGoshi ES3C28P flasher.

No USB access on import. Factory writing always targets chip ESP32-S3 at 0x0.
"Update" backs up documented device state, writes the full paired factory
image, then restores it. It does NOT patch an incompatible native firmware.
"""
import contextlib
from dataclasses import dataclass
import hashlib
import io
import json
from pathlib import Path
import re
import sys
import time
import zipfile

from tools.medvegosher.profiles import (DEFAULT_PROFILE, ESP_CHIPS,
                                        get_profile, require_flashable)

BOARD = "ES3C28P"
FACTORY = "medvegoshi-es3c28p-FACTORY-UNTESTED.bin"
NATIVE = "medvegoshi-es3c28p-experimental.bin"
APP = "medvegoshi-es3c28p-app-UNTESTED.zip"
META = "BUILD-METADATA.json"
SUMS = "SHA256SUMS"
FLASH_BYTES = 16 * 1024 * 1024
VFS_OFFSET = 0x200000
SPEED = 921600
BAUD_MIN = 9600
BAUD_MAX = 2000000
BAUD_PRESETS = (115200, 230400, 460800, 921600, 1500000, 2000000)


def parse_baud(value):
    """Validate manual serial baud without silently substituting a preset."""
    if isinstance(value, bool):
        raise ValueError("Скорость должна быть целым числом")
    raw = str(value).strip()
    if not re.fullmatch(r"[0-9]+", raw):
        raise ValueError("Скорость должна быть целым числом, бит/с")
    baud = int(raw)
    if not BAUD_MIN <= baud <= BAUD_MAX:
        raise ValueError("Допустимая скорость: %d–%d бит/с" % (BAUD_MIN, BAUD_MAX))
    return baud

# Explicitly reviewed locations. User-defined files are NOT preserved.
USER_FILES = ("wifi.json", "config.json", "clima.json", "capi.json",
              "brain.bin", "brain.bak", "es3c28p_volume.cfg")
USER_DIRS = ("pet_saves",)


def _sha(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


class BundleError(ValueError):
    pass


class Bundle:
    def __init__(self, directory, profile=DEFAULT_PROFILE):
        self.profile = require_flashable(profile)
        self.root = Path(directory).resolve()
        self.factory = self.root / self.profile.factory_file
        self.native = self.root / self.profile.native_file
        self.app = self.root / self.profile.app_file
        self.metadata = None

    def verify(self):
        p = self.profile
        names = {p.factory_file, p.native_file, p.app_file, META, SUMS}
        for name in names:
            if not (self.root / name).is_file():
                raise BundleError("Файл комплекта отсутствует: " + name)
        meta = json.loads((self.root / META).read_text(encoding="utf-8"))
        if (meta.get("schema_version") != 1 or
                meta.get("board_id") != p.board_tag or
                meta.get("target_chip") != p.chip or
                meta.get("flash_size_bytes") != p.flash_bytes or
                meta.get("factory_offset") != p.factory_offset or
                meta.get("factory_image") != p.factory_file or
                meta.get("filesystem") != p.data_format or
                meta.get("status") != "BUILT_NOT_HARDWARE_TESTED"):
            raise BundleError("Комплект не соответствует выбранному профилю платы")
        checks = {}
        for line in (self.root / SUMS).read_text(encoding="utf-8").splitlines():
            parts = line.split("  ", 1)
            if len(parts) != 2 or not re.fullmatch(r"[a-f0-9]{64}", parts[0]):
                raise BundleError("Некорректный SHA256SUMS")
            digest, name = parts
            if (not name or "/" in name or "\\" in name or name in checks):
                raise BundleError("Неправильное имя файла в SHA256SUMS")
            checks[name] = digest
        if not names.difference({SUMS}).issubset(checks):
            raise BundleError("Неполный контрольный список")
        for name, digest in checks.items():
            path = self.root / name
            if not path.is_file() or _sha(path) != digest:
                raise BundleError("Контрольная сумма не совпала: " + name)
        if self.factory.stat().st_size != p.flash_bytes:
            raise BundleError("Неверный размер заводского образа для профиля")
        size = self.native.stat().st_size
        if not (0 < size <= VFS_OFFSET):
            raise BundleError("Нативная прошивка выходит за пределы 0x200000")
        with self.native.open("rb") as native, self.factory.open("rb") as factory:
            while True:
                block = native.read(65536)
                if not block:
                    break
                if block != factory.read(len(block)):
                    raise BundleError("Заводской образ не соответствует нативной прошивке")
        with zipfile.ZipFile(self.app) as archive:
            members = archive.infolist()
            paths = [m.filename for m in members]
            if (len(paths) != len(set(paths)) or SUMS not in paths or
                    "es3_game_app.py" not in paths or
                    any(p.startswith("/") or "\\" in p or
                        ".." in p.split("/") or p.lower() in ("main.py", "boot.py")
                        or m.is_dir() or m.file_size > 512 * 1024
                        for p, m in zip(paths, members)) or
                    sum(m.file_size for m in members) > 6 * 1024 * 1024):
                raise BundleError("Повреждён или неподходящий архив игры")
            index = archive.read(SUMS)
            index_hash = hashlib.sha256(index).hexdigest()
            if index_hash != meta.get("application_index_sha256"):
                raise BundleError("Контрольный индекс игры не совпадает с прошивкой")
            entries = {}
            for line in index.decode("ascii").splitlines():
                d, sep, p = line.partition("  ")
                if not sep or not re.fullmatch(r"[a-f0-9]{64}", d) or p in entries:
                    raise BundleError("Неверный индекс файлов игры")
                entries[p] = d
            if set(entries) != set(paths) - {SUMS}:
                raise BundleError("Неполный список игровых файлов")
            for p, d in entries.items():
                if hashlib.sha256(archive.read(p)).hexdigest() != d:
                    raise BundleError("Файл игры не прошёл проверку: " + p)
        self.metadata = meta
        return index_hash


def verify_esptool_stub_data(stub_dir=None):
    """Check that PyInstaller shipped the esptool ESP32-S3 flasher stub.

    Validate files via esptool's own expected path, without connecting to
    serial hardware. Missing stub data makes a frozen EXE unable to flash.
    """
    if stub_dir is None:
        from esptool.loader import StubFlasher
        stub_dir = Path(StubFlasher.STUB_DIR)
        subdirs = StubFlasher.STUB_SUBDIRS
    else:
        stub_dir = Path(stub_dir)
        subdirs = ("2", "1")
    candidates = [stub_dir / str(version) / "esp32s3.json"
                  for version in subdirs]
    for path in candidates:
        if path.is_file():
            try:
                payload = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError) as exc:
                raise RuntimeError("Некорректный esptool ESP32-S3 flasher stub: " +
                                   str(path)) from exc
            if (not isinstance(payload, dict) or not payload.get("text") or
                    not isinstance(payload.get("entry"), int)):
                raise RuntimeError("Повреждён esptool ESP32-S3 flasher stub: " +
                                   str(path))
            return path
    raise RuntimeError("В составе EXE отсутствует ESP32-S3 flasher stub JSON: " +
                       str(stub_dir))


def ports():
    from serial.tools import list_ports
    return [(p.device, p.description) for p in list_ports.comports()]


@dataclass(frozen=True)
class ProbeResult:
    chip: str
    flash_bytes: int
    output: str


_CHIP_RE = re.compile(
    r"(?i)(?:Chip is|Detected chip type:|Chip type:)\s*"
    r"(ESP32(?:-(?:S2|S3|C2|C3|C6|H2|P4))?)\b"
)
_FLASH_RE = re.compile(
    r"(?i)Detected flash size:\s*(\d+)\s*(MiB|MB|KiB|KB)\b"
)


def parse_probe_output(output):
    """Fail closed: a USB serial port and an ESP32-S3 are not board IDs."""
    chips = {chip.lower().replace("-", "") for chip in _CHIP_RE.findall(output)}
    if len(chips) != 1 or next(iter(chips)) not in ESP_CHIPS:
        raise RuntimeError("Невозможно однозначно определить модель чипа ESP32")
    match = _FLASH_RE.search(output)
    if not match:
        raise RuntimeError("Размер Flash не определяется: запись запрещена")
    number, unit = match.groups()
    scale = 1024 * 1024 if unit.lower() in ("mb", "mib") else 1024
    size = int(number) * scale
    if size < 1024 * 1024 or size > 256 * 1024 * 1024:
        raise RuntimeError("Некорректный объём Flash")
    return ProbeResult(chips.pop(), size, output)


def probe(port, report=print, esptool_module=None):
    """Read-only ROM probe. Esptool v5 autodetects the silicon family."""
    if not isinstance(port, str) or not re.fullmatch(r"COM\d{1,3}", port, re.I):
        raise ValueError("Выберите корректный COM-порт")
    if esptool_module is None:
        import esptool as esptool_module
    capture = _Capture()
    try:
        with contextlib.redirect_stdout(capture), contextlib.redirect_stderr(capture):
            esptool_module.main(["--chip", "auto", "--port", port,
                                 "--baud", "115200", "flash-id"])
    except SystemExit as exc:
        if exc.code not in (0, None):
            raise RuntimeError("esptool не смог прочитать Flash ID") from exc
    result = parse_probe_output(capture.getvalue())
    report("Чип: %s, Flash: %d МиБ" %
           (result.chip.upper(), result.flash_bytes // (1024 * 1024)))
    return result


def require_compatible_hardware(profile, detected):
    profile = require_flashable(profile)
    if not isinstance(detected, ProbeResult):
        raise RuntimeError("Не получены данные аппаратной проверки")
    if detected.chip != profile.chip:
        raise RuntimeError("Чип %s не совпадает с профилем %s" %
                           (detected.chip, profile.chip))
    if detected.flash_bytes != profile.flash_bytes:
        raise RuntimeError("Объём Flash %d не совпадает с профилем %d" %
                           (detected.flash_bytes, profile.flash_bytes))
    return True


@contextlib.contextmanager
def _esptool_flash_progress(progress):
    """Hook the esptool 5.x logger's native progress API, not terminal output.

    The native hook is temporary and restored even on failed writes.
    Older/fake esptool implementations can still use _Reporter as fallback.
    """
    if progress is None:
        yield
        return
    try:
        from esptool.logger import log
        previous = log.progress_bar
    except (ImportError, AttributeError):
        yield
        return

    def send(cur_iter, total_iters, prefix="", suffix="", bar_length=30):
        description = (str(prefix) + " " + str(suffix)).lower()
        if total_iters and any(t in description for t in
                               ("writing", "flashing", "write flash")):
            pct = max(0, min(100, int(100 * cur_iter / total_iters)))
            progress(pct)
        return previous(cur_iter, total_iters, prefix, suffix, bar_length)

    log.progress_bar = send
    try:
        yield
    finally:
        log.progress_bar = previous


def flash(port, image, report=print, baud=SPEED, esptool_module=None,
          profile=DEFAULT_PROFILE, probe_fn=None, progress=None):
    """Profile-constrained complete factory flash after ROM and SHA checks."""
    profile = require_flashable(profile)
    if not isinstance(port, str) or not re.fullmatch(r"COM\d{1,3}", port, re.I):
        raise ValueError("Выберите корректный COM-порт")
    baud = parse_baud(baud)
    image = Path(image).resolve()
    if image.name != profile.factory_file:
        raise BundleError("Выбранный BIN не соответствует профилю платы")
    package = Bundle(image.parent, profile)
    package.verify()  # Never flash a standalone arbitrary 16 MiB binary.
    if image != package.factory:
        raise BundleError("Неверный заводской образ")
    if esptool_module is None:
        import esptool as esptool_module
    detected = (probe_fn(port) if probe_fn is not None
                else probe(port, report=report, esptool_module=esptool_module))
    require_compatible_hardware(profile, detected)
    report("Профиль: %s | COM: %s | скорость: %d" %
           (profile.label, port, baud))
    args = ["--chip", profile.chip, "--port", port, "--baud", str(baud),
            "--before", "default-reset", "--after", "hard-reset",
            "write-flash", hex(profile.factory_offset), str(image)]
    try:
        with _esptool_flash_progress(progress), contextlib.redirect_stdout(_Reporter(report, progress)), contextlib.redirect_stderr(_Reporter(report, progress)):
            esptool_module.main(args)
    except SystemExit as exc:
        if exc.code not in (0, None):
            raise RuntimeError("esptool: код ошибки %s" % exc.code) from exc
    report("Прошивка записана. Отсоедините режим BOOT для запуска.")



@dataclass(frozen=True)
class ExternalImage:
    path: Path
    offset: int
    size: int
    sha256: str
    starts_with_esp_header: bool


def parse_flash_offset(text):
    """Accept an explicit integer address; never guess one from a filename."""
    if type(text) is int:
        value = text
    elif isinstance(text, str) and text.strip():
        try:
            value = int(text.strip(), 0)
        except ValueError:
            raise ValueError("Адрес записи должен быть числом, например 0x0 или 0x10000") from None
    else:
        raise ValueError("Укажите адрес записи")
    if value < 0 or value % 4096:
        raise ValueError("Адрес записи должен быть кратен сектору 4096 байт")
    return value


def inspect_external_bin(path, offset="0x0", flash_bytes=None):
    """Review user-selected raw BIN without requiring a MedveGoshi manifest.

    This only validates bounds and computes SHA256. A .bin file does not
    prove hardware compatibility, correctness, or bootability.
    """
    filename = Path(path).expanduser().resolve()
    if filename.suffix.lower() != ".bin" or not filename.is_file():
        raise BundleError("Выберите существующий файл прошивки .bin")
    address = parse_flash_offset(offset)
    size = filename.stat().st_size
    if size < 24:
        raise BundleError("BIN слишком мал для ESP32")
    if size > 256 * 1024 * 1024:
        raise BundleError("BIN превышает допустимый размер")
    if flash_bytes is not None:
        if type(flash_bytes) is not int or flash_bytes <= 0:
            raise ValueError("Некорректный объём Flash")
        if address >= flash_bytes or size > flash_bytes - address:
            raise BundleError("BIN не помещается во Flash по выбранному адресу")
    with filename.open("rb") as stream:
        magic = stream.read(1) == b"\xe9"
    return ExternalImage(filename, address, size, _sha(filename), magic)


def local_firmware_bins(directory):
    """List optional BIN images next to the executable and in firmware/.

    Files remain external and can be replaced without rebuilding the EXE.
    """
    root = Path(directory).expanduser()
    found = []
    for folder in (root, root / "firmware"):
        if not folder.is_dir():
            continue
        found.extend(str(p.resolve()) for p in folder.iterdir()
                     if p.is_file() and p.suffix.lower() == ".bin")
    return tuple(sorted(set(found), key=lambda s: s.casefold()))


def _check_external_rom(rom, profile):
    chip = rom.CHIP_NAME.lower().replace("-", "")
    if chip != profile.chip:
        raise RuntimeError("Выбранный профиль не соответствует обнаруженному процессору")
    if rom.secure_download_mode:
        raise RuntimeError("Безопасный режим загрузки: ручная запись запрещена")
    try:
        if chip == "esp32":
            # The original ESP32 ROM has no GET_SECURITY_INFO command;
            # esptool's ESP32ROM reads the corresponding eFuses directly.
            protected = (rom.get_secure_boot_enabled() or
                         rom.get_flash_encryption_enabled())
        else:
            info = rom.get_security_info()
            secure = info["parsed_flags"]["SECURE_BOOT_EN"]
            count = info["flash_crypt_cnt"]
            if not isinstance(secure, bool) or type(count) is not int or count < 0:
                raise ValueError("Неизвестный ответ ROM")
            protected = secure or bool(count.bit_count() % 2)
    except Exception as exc:
        raise RuntimeError("Не удалось проверить Secure Boot и шифрование Flash") from exc
    if protected:
        raise RuntimeError("Secure Boot / шифрование Flash: ручная запись запрещена")
    return chip


def flash_external(port, image, offset="0x0", report=print, baud=SPEED,
                   profile=DEFAULT_PROFILE, acknowledged=False, progress=None,
                   expected_image=None, cmds_module=None):
    """Expert mode: probe, write and compare bytes on a single serial session.

    The operator must identify the PCB; ROM only knows the silicon and Flash.
    Reboot only after successful readback of the exact acknowledged bytes.
    """
    p = get_profile(profile)
    if acknowledged is not True:
        raise PermissionError("Требуется подтверждение ручной прошивки")
    if not isinstance(port, str) or not re.fullmatch(r"COM\d{1,3}", port, re.I):
        raise ValueError("Выберите COM-порт")
    baud = parse_baud(baud)
    draft = inspect_external_bin(image, offset)
    if expected_image is not None and draft != expected_image:
        raise RuntimeError("Файл BIN изменился после подтверждения")
    if cmds_module is None:
        from esptool import cmds as cmds_module

    if report is print:
        output = sys.stdout
        report = lambda line: print(line, file=output)
    capture = _Reporter(report, progress)
    with _esptool_flash_progress(progress), contextlib.redirect_stdout(capture), contextlib.redirect_stderr(capture):
        rom = cmds_module.detect_chip(port)
        try:
            chip = _check_external_rom(rom, p)
            esp = cmds_module.run_stub(rom)
            if not esp.IS_STUB:
                raise RuntimeError("Нет доступа к контрольному чтению Flash: запись запрещена")
            if baud != 115200:
                esp.change_baud(baud)
            cmds_module.attach_flash(esp)
            capacity = cmds_module.detect_flash_size(esp)
            match = re.fullmatch(r"([1-9][0-9]*)(KB|MB)", capacity or "")
            if not match:
                raise RuntimeError("Не удалось определить объём Flash")
            flash_bytes = int(match[1]) * (1024 if match[2] == "KB" else 1024**2)
            if p.flash_bytes and flash_bytes != p.flash_bytes:
                raise RuntimeError("Объём Flash не совпадает с выбранным профилем")
            if draft.offset >= flash_bytes or draft.size > flash_bytes - draft.offset:
                raise BundleError("BIN не помещается во Flash по выбранному адресу")
            # Do not let esptool reopen a mutable path after approval.
            with draft.path.open("rb") as stream:
                data = stream.read(draft.size + 1)
            if len(data) != draft.size or hashlib.sha256(data).hexdigest() != draft.sha256:
                raise RuntimeError("Файл BIN изменился во время проверки")

            report("ВНЕШНИЙ ОБРАЗ: %s (%d байт), адрес %s" %
                   (draft.path.name, draft.size, hex(draft.offset)))
            report("SHA256: " + draft.sha256)
            if not draft.starts_with_esp_header:
                report("ПРЕДУПРЕЖДЕНИЕ: нет ESP image header в начале BIN.")
            report("Профиль: %s, чип: %s, Flash: %s" % (p.label, chip, capacity))
            cmds_module.write_flash(esp, [(draft.offset, data)])
            for pos in range(0, len(data), 1024 * 1024):
                expected = data[pos:pos + 1024 * 1024]
                readback = cmds_module.read_flash(
                    esp, draft.offset + pos, len(expected), no_progress=True)
                if readback != expected:
                    raise RuntimeError("Контрольное чтение Flash не совпало; перезагрузка отменена")
            esp.hard_reset()
        finally:
            rom._port.close()
            capture.flush()
    report("BIN записан и сверен. Запуск сторонней прошивки не проверен.")
    return draft


class _Capture(io.TextIOBase):
    def __init__(self):
        self.parts = []
    @property
    def buffer(self):
        return self  # Some mpremote versions write REPL output to stdout.buffer.
    def write(self, text):
        if isinstance(text, bytes):
            self.parts.append(text.decode("utf-8", "replace"))
        else:
            self.parts.append(str(text))
        return len(text)
    def flush(self):
        pass
    def getvalue(self):
        return "".join(self.parts)


class _Reporter(_Capture):
    """Parse actual esptool progress, including carriage-return updates."""
    _pct_re = re.compile(r"(?<![\d.])(100(?:\.0+)?|\d{1,2}(?:\.\d+)?)\s*%")

    def __init__(self, report, progress=None):
        super().__init__()
        self.report = report
        self.progress = progress
        self._pending = ""
        self._last_percent = -1

    def write(self, text):
        super().write(text)
        self._pending += (text.decode("utf-8", "replace")
                          if isinstance(text, bytes) else str(text))
        sections = re.split(r"[\r\n]", self._pending)
        self._pending = sections.pop()
        for line in sections:
            self._line(line)
        self._progress(self._pending)
        return len(text)

    def _progress(self, line):
        if self.progress is None or not re.search(
                r"(?i)writing at|write.flash|flashing", line):
            return
        matches = self._pct_re.findall(line)
        if matches:
            pct = int(float(matches[-1]))
            if self._last_percent < pct <= 100:
                self._last_percent = pct
                self.progress(pct)

    def _line(self, line):
        self._progress(line)
        line = line.strip()
        if line and not (self._pct_re.search(line) and
                         re.search(r"(?i)writing at|write.flash|flashing", line)):
            self.report(line)

    def flush(self):
        if self._pending.strip():
            self._line(self._pending)
        self._pending = ""


def remote(port, commands, *, mpremote_main=None):
    """Call bundled mpremote in-process (works in PyInstaller onefile)."""
    if not re.fullmatch(r"COM\d{1,3}", port, re.I):
        raise ValueError("Выберите COM-порт")
    if mpremote_main is None:
        from mpremote.main import main as mpremote_main
    prior = sys.argv
    out = _Capture()
    sys.argv = ["mpremote", "connect", port] + list(commands)
    try:
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            try:
                result = mpremote_main()
            except SystemExit as exc:
                if exc.code not in (0, None):
                    raise RuntimeError("Связь с MicroPython прервана") from None
        if isinstance(result, int) and result != 0:
            raise RuntimeError("mpremote: операция завершилась ошибкой")
    finally:
        sys.argv = prior
    return out.getvalue()


def _device_listing(port, remote_fn=remote):
    expr = ("import os; print('MG-DATA:' + ','.join("
            "p for p in " + repr(USER_FILES + USER_DIRS) +
            " if p in os.listdir()))")
    output = remote_fn(port, ["exec", expr])
    for line in output.splitlines():
        if line.strip().startswith("MG-DATA:"):
            found = line.strip().split("MG-DATA:", 1)[1]
            return set(filter(None, found.split(",")))
    raise RuntimeError("Не удалось прочитать список сохранений MicroPython")


def backup(port, destination, report=print, remote_fn=remote):
    destination = Path(destination)
    if destination.exists() and any(destination.iterdir()):
        raise FileExistsError("Папка резервной копии должна быть пустой")
    destination.mkdir(parents=True, exist_ok=True)
    found = _device_listing(port, remote_fn)
    report("Сохранение пользовательских файлов в: " + str(destination))
    for name in sorted(found):
        if name in USER_DIRS:
            remote_fn(port, ["fs", "cp", "-r", ":" + name, str(destination)])
            if not (destination / name).is_dir():
                raise RuntimeError("Не удалось скопировать каталог " + name)
        elif name in USER_FILES:
            remote_fn(port, ["fs", "cp", ":" + name, str(destination / name)])
            if not (destination / name).is_file():
                raise RuntimeError("Не удалось сохранить " + name)
        report("Сохранено: " + name)
    # No secrets are written to logs; Wi-Fi backup remains in the user's folder.
    (destination / "backup-index.json").write_text(
        json.dumps(sorted(found), ensure_ascii=False, indent=2), encoding="utf-8")
    return sorted(found)


def restore(port, source, report=print, remote_fn=remote):
    source = Path(source)
    names = json.loads((source / "backup-index.json").read_text(encoding="utf-8"))
    if not isinstance(names, list) or not set(names) <= set(USER_FILES + USER_DIRS):
        raise ValueError("Неподходящий список резервной копии")
    # Keep index separate. Do not transfer host paths or arbitrary files.
    for name in names:
        path = source / name
        if name in USER_DIRS:
            if not path.is_dir():
                raise FileNotFoundError(name)
            remote_fn(port, ["fs", "cp", "-r", str(path), ":"])
        else:
            if not path.is_file():
                raise FileNotFoundError(name)
            remote_fn(port, ["fs", "cp", str(path), ":" + name])
        report("Восстановлено: " + name)


def wifi_script(ssid, password):
    if not isinstance(ssid, str) or not isinstance(password, str):
        raise ValueError("SSID и пароль должны быть строками")
    if not 1 <= len(ssid.encode("utf-8")) <= 32:
        raise ValueError("SSID должен занимать 1–32 байта")
    if password and not 8 <= len(password.encode("utf-8")) <= 63:
        raise ValueError("Пароль WPA2 должен занимать 8–63 байта")
    # repr(JSON) ensures quotes and other characters cannot inject code.
    payload = json.dumps({"ssid": ssid, "senha": password}, ensure_ascii=True)
    return (
        "import os, json\n"
        "p=json.loads(" + repr(payload) + ")\n"
        "with open('wifi.json.new','w') as f:\n"
        " f.write(json.dumps(p))\n"
        "try:\n os.remove('wifi.json')\nexcept OSError:\n pass\n"
        "os.rename('wifi.json.new','wifi.json')\n"
        "print('MG-WIFI-SAVED')\n"
    )


def configure_wifi(port, ssid, password, remote_fn=remote):
    try:
        result = remote_fn(port, ["exec", wifi_script(ssid, password)])
    except Exception as exc:
        raise RuntimeError("Не удалось записать Wi-Fi по USB (без вывода пароля)") from None
    if "MG-WIFI-SAVED" not in result:
        raise RuntimeError("Устройство не подтвердило запись Wi-Fi")
    return True


def scan_wifi(port, remote_fn=remote):
    code = ("import network,json\n"
            "s=network.WLAN(network.STA_IF)\n"
            "s.active(True)\n"
            "print('MG-NETWORKS:'+json.dumps([r[0].decode('utf-8','replace') for r in s.scan()][:20]))")
    result = remote_fn(port, ["exec", code])
    for line in result.splitlines():
        if line.strip().startswith("MG-NETWORKS:"):
            return json.loads(line.strip().split("MG-NETWORKS:", 1)[1])
    raise RuntimeError("Устройство не вернуло список сетей")


def micropython_diagnostics(port, remote_fn=remote):
    """Read-only USB checks for board firmware, RAM and I2C devices.

    On-device screen/audio/touch still require the built-in Diagnostics UI.
    """
    script = (
        "import gc,sys,os,machine\n"
        "print('MG-FW:'+str(sys.implementation))\n"
        "print('MG-RAM:'+str(gc.mem_free()))\n"
        "print('MG-STORAGE:'+str(os.statvfs('/')[3]))\n"
        "p=machine.Pin\n"
        "bus=machine.I2C(0,scl=p(15),sda=p(16),freq=400000)\n"
        "print('MG-I2C:'+','.join(hex(x) for x in bus.scan()))\n"
        "try:\n import pip_native\n print('MG-PIP:'+str(pip_native.ABI_VERSION))\n"
        "except Exception as e:\n print('MG-PIP:ERR:'+str(e))\n"
        "try:\n import medve_rgb565\n print('MG-RGB565:'+str(medve_rgb565.FONT_ABI))\n"
        "except Exception as e:\n print('MG-RGB565:ERR:'+str(e))\n"
    )
    output = remote_fn(port, ["exec", script])
    lines = [line.strip() for line in output.splitlines()
             if line.strip().startswith("MG-")]
    if not any(line.startswith("MG-FW:") for line in lines):
        raise RuntimeError("Устройство не вернуло отчёт MicroPython")
    return "\n".join(lines)


def pet_performance_diagnostics(port, remote_fn=remote):
    """Measure ESP32 offscreen RGB565 rendering, and read optional game telemetry.

    Offscreen throughput is NOT the on-screen FPS or pet startup duration.
    Actual pet FPS requires firmware to publish a telemetry file.
    This command runs through the MicroPython REPL and may interrupt the game.
    """
    script = (
        "import gc,time,sys,json\n"
        "gc.collect()\n"
        "print('MG-BENCH:FREE-BEFORE:'+str(gc.mem_free()))\n"
        "try:\n"
        " import framebuf\n"
        " w=64\n"
        " buf=bytearray(w*w*2)\n"
        " fb=framebuf.FrameBuffer(buf,w,w,framebuf.RGB565)\n"
        " n=120\n"
        " t=time.ticks_us()\n"
        " for i in range(n):\n"
        "  fb.fill(i & 65535)\n"
        "  fb.fill_rect(i%48,i%48,16,16,65535-i)\n"
        " elapsed=max(1,time.ticks_diff(time.ticks_us(),t))\n"
        " print('MG-BENCH:OFFSCREEN-64-RGB565-FPS:'+str(n*1000000//elapsed))\n"
        " print('MG-BENCH:OFFSCREEN-64-US-PER-FRAME:'+str(elapsed//n))\n"
        "except Exception as e:\n"
        " print('MG-BENCH:OFFSCREEN-ERROR:'+str(e))\n"
        "gc.collect()\n"
        "print('MG-BENCH:FREE-AFTER:'+str(gc.mem_free()))\n"
        "try:\n"
        " with open('/medvegoshi/perf.json','r') as f:\n"
        "  metrics=json.load(f)\n"
        " for k in ('pet','fps','frame_ms','startup_ms','free_heap'):\n"
        "  if k in metrics:\n"
        "   print('MG-PET:'+k.upper()+':'+str(metrics[k]))\n"
        "except OSError:\n"
        " print('MG-PET:UNAVAILABLE:прошивка не публикует /medvegoshi/perf.json')\n"
        "except Exception as e:\n"
        " print('MG-PET:ERROR:'+str(e))\n"
    )
    output = remote_fn(port, ["exec", script])
    lines = [line.strip() for line in output.splitlines()
             if line.strip().startswith(("MG-BENCH:", "MG-PET:"))]
    if not any(line.startswith("MG-BENCH:FREE-BEFORE:") for line in lines):
        raise RuntimeError("Устройство не вернуло результат теста производительности")
    return "\n".join(lines)
