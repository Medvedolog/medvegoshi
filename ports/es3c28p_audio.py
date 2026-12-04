"""Optional ES3C28P sound: ES8311 + active-low FM8002E via common Pip PCM engine.
The microphone path is NOT active, pending physical codec ADC bring-up.
"""
import os
import math
from ports.amoled_v1_audio import (V1Audio, DEFAULT_VOLUME, MAX_VOLUME,
                                   DAC_VOLUME, _TONE, _PIP, SAMPLE_RATE,
                                   FRAMES, FRAME_BYTES)
from ports.es3c28p_soundbank import (MELODIES, RAW_NAMES, VOICE_NAMES,
                                     MAX_RAW_BYTES, raw_path)
from ports.es3c28p import AUDIO

_RAW, _SEQUENCE = 4, 5
# A bounded smooth ES3C28P diagnostic signal. The inherited square wave
# has strong harmonics and is not suitable for judging codec distortion.
_SINE64 = tuple(int(4096 * math.sin(2 * math.pi * n / 64)) for n in range(64))

class NoCodec(RuntimeError):
    pass


# Five intentionally capped DAC steps. "100%" in the UI is the safe
# MedveGoshi range, not unrestricted ES8311 +dB hardware gain.
VOLUME_REGS = (0x50, 0x70, 0x88, 0xA0, MAX_VOLUME)
DEFAULT_VOLUME_STEP = 3
VOLUME_PATH = "es3c28p_volume.cfg"


def load_volume_step(path=VOLUME_PATH):
    try:
        with open(path, "r") as fp:
            content = fp.read(3).strip()
        n = int(content)
        if 0 <= n < len(VOLUME_REGS):
            return n
    except (OSError, ValueError, TypeError):
        pass
    return DEFAULT_VOLUME_STEP


def save_volume_step(step, path=VOLUME_PATH):
    if type(step) is not int or not 0 <= step < len(VOLUME_REGS):
        return False
    # A one-byte setting in LittleFS. Corrupt/partial content is ignored
    # at startup and falls back to the default.
    try:
        with open(path, "w") as fp:
            fp.write(str(step))
        return True
    except OSError as exc:
        print("ES3C28P volume setting not saved:", exc)
        return False


# ESP-IDF ES8311 coefficients: BCLK=1,024,000Hz (16kHz, 32-bit stereo)
# 0x02=0x10, 0x06=0x03, 0x07=0x00, 0x08=0xFF.
# V1's register 0x07=0x10 is not valid for this timing. Do not edit
# the untested AMOLED V1 code while bringing up this physical ES3C28P.
class ES3Audio(V1Audio):
    # 16 KiB / 128 KiB/s = 128 ms of I2S stream headroom.
    # Background feeder normally wakes every 4 ms; extra DMA capacity
    # absorbs occasional long SPI and garbage-collection pauses.
    I2S_BUFFER_BYTES = 16384

    def _render_sine(self):
        """ES3 synthesized sine PCM16 -> 32-bit stereo slots, no allocations."""
        mono, out = self._mono, self._stereo
        frames = min(FRAMES, self._tone_total - self._tone_at)
        for i in range(frames):
            # Linear interpolation avoids the sharp discontinuities of the
            # old square-wave diagnostic without expensive per-sample sin().
            table_phase = self._phase * 64
            idx, remainder = divmod(table_phase, SAMPLE_RATE)
            v0 = _SINE64[idx & 63]
            v1 = _SINE64[(idx + 1) & 63]
            v = v0 + (v1 - v0) * remainder // SAMPLE_RATE
            envelope = min(64, self._tone_at, self._tone_total - 1 - self._tone_at)
            v = v * envelope // 64
            lo, hi = v & 255, (v >> 8) & 255
            p = i * FRAME_BYTES
            out[p] = out[p+1] = out[p+4] = out[p+5] = 0
            out[p+2] = out[p+6] = lo
            out[p+3] = out[p+7] = hi
            self._phase = (self._phase + self._freq) % SAMPLE_RATE
            self._tone_at += 1
        self._more = self._tone_at < self._tone_total
        self._offset, self._end = 0, frames * FRAME_BYTES

    def tocar(self, name):
        if not self.ligado or not isinstance(name, str):
            return False
        if name == "diagnostico":
            # A physical speaker check, never replaced by a stored sample.
            self._pending = (_TONE, (880, 800))
            return True
        if len(name) == 5 and name[:4] == "fala" and name[4] in "1234":
            # Source fala1..4 RAW are absent (Pixabay download script only).
            # Reuse native MIT C voice synthesis, not a nonexistent file.
            if self.native_voice_available:
                self._pending = (_PIP, VOICE_NAMES[int(name[4])-1])
            else:
                self._pending = (_SEQUENCE, ((640, 120), (900, 90),
                                             (540, 160)))
            return True
        if name in RAW_NAMES:
            # Defer all flash IO to atualizar(), not the touch handler.
            self._pending = (_RAW, name)
            return True
        if name in MELODIES:
            self._pending = (_SEQUENCE, MELODIES[name])
            return True
        return super().tocar(name)

    def _close_sample(self):
        handle = getattr(self, "_sample_file", None)
        self._sample_file = None
        if handle is not None:
            handle.close()

    def _start(self, now):
        self._diagnostic_tone = self._pending == (_TONE, (880, 800))
        if self._pending is None or self._pending[0] not in (_RAW, _SEQUENCE):
            return super()._start(now)
        self._close_sample()
        kind, payload = self._pending
        self._pending = None
        self._kind = kind
        if kind == _RAW:
            path = raw_path(payload)
            try:
                size = os.stat(path)[6]
                if not 0 < size <= MAX_RAW_BYTES or size % 4:
                    raise ValueError("Invalid bundled PCM size")
                self._sample_file = open(path, "rb")
                self._raw_remaining = size
                self._raw_buf = bytearray(FRAMES * 4)
            except (OSError, ValueError):
                # Missing or damaged asset: emit original multi-note melody,
                # never reclassify it as successful PCM playback.
                self._close_sample()
                print("ES3C28P PCM fallback:", payload)
                self._kind = _SEQUENCE
                payload = MELODIES[payload]
        if self._kind == _SEQUENCE:
            self._sequence = payload
            self._seq_index = 0
            self._seq_active = False
        # Identical zeroed primer and DMA/PA sequencing as the V1 driver.
        for i in range(len(self._stereo)):
            self._stereo[i] = 0
        self._started = now
        self._active = self._more = self._prime = True
        self._offset, self._end = 0, len(self._stereo)

    def _render(self):
        # The ES3C28P speaker uses smooth sine synthesis for ALL generated
        # tones, including ordinary pet sounds. The diagnostic-only fix did
        # not help short melodies that still inherited V1 square waves.
        # PCM assets and C native Pip voice remain unchanged.
        if self._kind == _TONE:
            return self._render_sine()
        if self._kind == _RAW:
            n = min(self._raw_remaining, FRAMES * 4)
            data = memoryview(self._raw_buf)[:n]
            read = self._sample_file.readinto(data)
            if read != n:
                raise OSError("Truncated bundled PCM file")
            out = self._stereo
            # Original files: interleaved signed 16-bit L,R. I2S expects
            # 32-bit L,R slots; left-shift samples by 16 without resampling.
            for i in range(n // 4):
                p, q = i * 4, i * FRAME_BYTES
                out[q] = out[q+1] = out[q+4] = out[q+5] = 0
                out[q+2], out[q+3] = data[p], data[p+1]
                out[q+6], out[q+7] = data[p+2], data[p+3]
            self._raw_remaining -= n
            self._more = self._raw_remaining > 0
            self._offset, self._end = 0, n * 2
            if not self._more:
                self._close_sample()
            return
        if self._kind == _SEQUENCE:
            if not self._seq_active:
                freq, ms = self._sequence[self._seq_index]
                self._seq_freq = freq
                self._freq = freq
                self._tone_total = max(1, ms * SAMPLE_RATE // 1000)
                self._tone_at = self._phase = 0
                self._seq_active = True
            # Render sequence notes as sine, not the V1 square wave.
            self._kind = _TONE
            try:
                self._render_sine()
            finally:
                self._kind = _SEQUENCE
            if not self._seq_freq:
                # hw.py's freq=0 means actual *silence* between notes.
                for i in range(self._end):
                    self._stereo[i] = 0
            if not self._more:
                self._seq_index += 1
                self._seq_active = False
                self._more = self._seq_index < len(self._sequence)
            return
        return super()._render()

    def close(self):
        self._close_sample()
        return super().close()

    def set_volume(self, value):
        """Change capped ES8311 DAC gain without toggling GPIO1 PA power."""
        if (type(value) is not int or value not in VOLUME_REGS or
                not self.available):
            raise ValueError("invalid ES3C28P DAC volume or closed codec")
        try:
            self._reg(DAC_VOLUME, value)
            if self._bus.readfrom_mem(AUDIO, DAC_VOLUME, 1) != bytes((value,)):
                raise NoCodec("ES8311 volume write/readback mismatch")
            self._volume = value
        except (OSError, NoCodec) as exc:
            self._fail(exc)
            raise

    def _mute(self):
        # Mute digital DAC before powering down the physical amplifier,
        # to reduce the audible pop at the end of each cue.
        try:
            if self._codec_claimed:
                self._reg(0x31, 0x60)
            if self._amplifying:
                self._clock.sleep_ms(8)
        finally:
            self._pa.value(0)
            self._amplifying = False
            self._warmup_until = None

    def _configure(self, volume):
        super()._configure(volume)
        self._reg(0x07, 0x00)
        self._reg(0x08, 0xFF)
        self._reg(0x0E, 0x02)
        for reg, expected in ((0x02, 0x10), (0x06, 0x03),
                              (0x07, 0x00), (0x08, 0xFF),
                              (0x09, 0x10), (0x0D, 0x01),
                              (0x12, 0x00), (0x13, 0x10)):
            data = self._bus.readfrom_mem(AUDIO, reg, 1)
            if data != bytes((expected,)):
                raise NoCodec("ES8311 register %02X expected %02X got %r"
                              % (reg, expected, data))


def codec_status(i2c, sound=None):
    """Read-only diagnostic snapshot for USB; never claims audible output."""
    found = {}
    for reg in (0x00, 0x01, 0x02, 0x06, 0x07, 0x08,
                0x09, 0x0D, 0x0E, 0x12, 0x13, 0x31, 0x32, 0xFD, 0xFE):
        try:
            found["%02X" % reg] = "%02X" % i2c.readfrom_mem(AUDIO, reg, 1)[0]
        except OSError as exc:
            found["%02X" % reg] = type(exc).__name__
    if sound is not None:
        found["driver"] = "active" if sound.available else "closed"
        found["last_error"] = sound.last_error
        found["busy"] = sound.busy
        found["amp_on"] = bool(sound._pa.value())
        found["stream"] = sound._tx is not None
        found["warmup"] = sound._warmup_until is not None
        found["feeder_threaded"] = bool(getattr(sound, "threaded", False))
        found["feeder_max_gap_ms"] = getattr(sound, "max_service_gap_ms", None)
        found["feeder_gaps_gt_64ms"] = getattr(sound, "service_delays_64ms", None)
    return found

class InvertedPA:
    def __init__(self, pin):
        self.pin = pin
    def value(self, level=None):
        return 1-self.pin.value() if level is None else self.pin.value(1-level)

def remap(machine):
    class Remapped:
        I2S = machine.I2S
        class Pin:
            OUT = machine.Pin.OUT
            def __new__(cls, number, mode=None, value=None):
                if number == 46:
                    return InvertedPA(machine.Pin(1, machine.Pin.OUT, value=1))
                # ES3C28P BruceDevices speaker_bus = BCLK5 / WS7 /
                # TX-DOUT8 / MCLK4; mic_bus = BCLK5 / RX-DIN6 / WS7.
                # Earlier GPIO8->GPIO6 remap wrongly drove the codec's ADC
                # output pin, resulting in PA clicks but no audible PCM.
                # V1's TX pin is already 8, so only change BCLK and WS.
                number = {9: 5, 45: 7}.get(number, number)
                if mode is None:
                    return machine.Pin(number)
                return machine.Pin(number, mode, value=value)
    return Remapped

def make_audio(i2c, *, machine_module=None, clock=None, select_module=None,
               native_module=None, volume=DEFAULT_VOLUME,
               background=True, thread_module=None):
    if type(volume) is not int or not 1 <= volume <= MAX_VOLUME:
        raise ValueError("Unsafe ES8311 volume")
    try:
        if i2c.readfrom_mem(AUDIO, 0xFD, 1) != b"\x83" or i2c.readfrom_mem(AUDIO, 0xFE, 1) != b"\x11":
            raise NoCodec("ES8311 identity mismatch")
    except OSError as exc:
        raise NoCodec("ES8311 not responding") from exc
    if machine_module is None:
        import machine as machine_module
    if clock is None:
        import time as clock
    if select_module is None:
        import select as select_module
    if native_module is None:
        try:
            import pip_native as native_module
        except ImportError:
            pass
    if not all(callable(getattr(native_module, name, None))
               for name in ("voice_start", "voice_render_into")):
        native_module = None
    backend = ES3Audio(i2c, remap(machine_module), native_module,
                       clock, select_module, volume)
    if not background:
        return backend
    if thread_module is None:
        try:
            import _thread as thread_module
        except ImportError:
            print("ES3C28P: no _thread; using frame-driven audio")
            return backend
    from ports.es3c28p_audio_feeder import AudioFeeder
    try:
        return AudioFeeder(backend, thread_module, clock)
    except Exception as exc:
        # Worker creation failed before it could own the codec. The original
        # single-threaded audio remains available and functional.
        print("ES3C28P: background audio unavailable:", exc)
        return backend
