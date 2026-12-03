"""Optional ES3C28P sound: ES8311 + active-low FM8002E via common Pip PCM engine.
The microphone path is NOT active, pending physical codec ADC bring-up.
"""
from ports.amoled_v1_audio import V1Audio, DEFAULT_VOLUME, MAX_VOLUME
from ports.es3c28p import AUDIO

class NoCodec(RuntimeError):
    pass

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
                # V1: BCLK9 / WS45 / DAC-DOUT8; ES3C28P: BCLK5 /
                # WS7 / DAC-DIN6. GPIO8 is *microphone* data from ES8311.
                number = {9: 5, 45: 7, 8: 6}.get(number, number)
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
    return V1Audio(i2c, remap(machine_module), native_module,
                   clock, select_module, volume)
