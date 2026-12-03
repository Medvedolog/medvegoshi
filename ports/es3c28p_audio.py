"""Optional ES3C28P sound: ES8311 + active-low FM8002E via common Pip PCM engine.
The microphone path is NOT active, pending physical codec ADC bring-up.
"""
from ports.amoled_v1_audio import (V1Audio, DEFAULT_VOLUME, MAX_VOLUME,
                                   DAC_VOLUME, _TONE)
from ports.es3c28p import AUDIO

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
    def tocar(self, name):
        if name == "diagnostico" and self.ligado:
            # Audible sustained tone. Very short UI blips can sound like
            # amplifier power-on transients rather than actual PCM output.
            self._pending = (_TONE, (880, 800))
            return True
        return super().tocar(name)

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
               native_module=None, volume=DEFAULT_VOLUME):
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
    return ES3Audio(i2c, remap(machine_module), native_module,
                    clock, select_module, volume)
