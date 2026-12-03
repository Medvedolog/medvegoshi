"""ES3C28P: full-game Noto font + ES8311 BCLK clock profile (host only)."""
import unittest
from ports import es3c28p_typography as text
from ports import v1_menu_font as noto
from ports import es3c28p_audio as audio


class FakeScreen:
    def __init__(self):
        self.pixels = {}
        self.writes = 0

    def fill_rect(self, x, y, w, h, color):
        self.writes += 1
        for yy in range(max(y, 0), min(y+h, 284)):
            for xx in range(max(x, 0), min(x+w, 240)):
                self.pixels[(xx, yy)] = color

    def pixel(self, x, y, color=None):
        if not (0 <= x < 240 and 0 <= y < 284):
            return None
        if color is not None:
            self.writes += 1
            self.pixels[x, y] = color
        return self.pixels.get((x, y), 0)


class Codec:
    def __init__(self):
        self.regs = {0xFD:0x83,0xFE:0x11}
        self.writes = []

    def writeto_mem(self, addr, reg, data):
        assert addr == 0x18
        self.regs[reg] = data[0]
        self.writes.append((reg, data[0]))

    def readfrom_mem(self, addr, reg, count):
        assert addr == 0x18 and count == 1
        return bytes((self.regs.get(reg, 0),))


class Clock:
    def sleep_ms(self, _): pass


class Tests(unittest.TestCase):
    def test_compact_is_noto_not_legacy_bitmap(self):
        fb = FakeScreen()
        font = text.Typography(fb)
        self.assertEqual(font.metrics("Сменить друга"), (text._small_width("Сменить друга"), 15))
        self.assertLess(font.measure("Сменить друга"), 104)
        self.assertLess(font.measure("Настройки", 2), 240)
        self.assertTrue(font.draw("Сменить друга", 116, 74, 0xffff, 1,
                                  (116, 73, 108, 14)))
        self.assertGreater(fb.writes, 40)
        self.assertTrue(font.draw("Настройки", 0, 0, 0xffff, 2,
                                  (0, 3, 240, 30)))
        self.assertTrue(font.draw("Недоступный 🐻", 5, 48, 0xffff))
        self.assertEqual(text._safe("🐻"), "?")
        self.assertEqual(font.draw("", 0, 0, 0xffff), True)

    def test_speaker_pin_direction_and_bounded_gain(self):
        self.assertEqual(audio.VOLUME_REGS[-1], audio.MAX_VOLUME)
        self.assertEqual(audio.load_volume_step("/nonexistent/es3-volume-test"), 3)
        self.assertFalse(audio.save_volume_step(7))
        self.assertFalse(audio.save_volume_step(-1))
        snd = object.__new__(audio.ES3Audio)
        bus = Codec()
        snd._bus = bus
        snd._volume = audio.VOLUME_REGS[2]
        snd._closed = False
        snd._enabled = True
        snd._pending = None
        self.assertTrue(snd.tocar("diagnostico"))
        self.assertEqual(snd._pending, (audio._TONE, (880, 800)))
        snd.set_volume(audio.VOLUME_REGS[3])
        self.assertEqual(bus.regs[0x32], audio.VOLUME_REGS[3])
        self.assertEqual(snd._volume, audio.VOLUME_REGS[3])

    def test_es8311_sample_rate_registers_match_16k_bclk_table(self):
        bus = Codec()
        snd = object.__new__(audio.ES3Audio)
        snd._bus = bus
        snd._clock = Clock()
        snd._volume = 0xA3
        snd._configure(0xA3)
        for reg, expected in ((0x01, 0xbf), (0x02, 0x10), (0x06, 0x03),
                              (0x07, 0x00), (0x08, 0xff), (0x09, 0x10),
                              (0x0d, 0x01), (0x0e, 0x02), (0x12, 0x00),
                              (0x13, 0x10)):
            self.assertEqual(bus.regs[reg], expected, "register %02X" % reg)
        self.assertEqual(bus.regs[0x32], 0xA3)
        self.assertEqual(bus.regs[0x31] & 0x60, 0x60)
        status = audio.codec_status(bus)
        self.assertEqual(status["07"], "00")
        self.assertEqual(status["FD"], "83")
        self.assertEqual(status["FE"], "11")


if __name__ == "__main__":
    unittest.main()
