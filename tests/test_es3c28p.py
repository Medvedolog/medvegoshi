"""Offline ES3C28P geometry and absent-device safety regression checks."""
import unittest
from ports import es3c28p as b

class FakeClock:
    n=0
    def ticks_ms(self): return self.n
    def ticks_diff(self,a,c): return a-c
    def localtime(self): return (2000,1,1,0,0,0,0,0)
    def time(self): return 0

class I2C:
    def __init__(self, raw): self.raw=raw
    def readfrom_mem(self,a,r,n):
        if (a,r,n)!=(0x38,2,5): raise AssertionError("Wrong touch address")
        return self.raw

class Tests(unittest.TestCase):
    def test_spi_window_encodes_last_row_as_two_bytes(self):
        panel = object.__new__(b.Tela)
        seen = []
        panel.cmd = lambda op, data=b"": seen.append((op, data))
        panel.cs = type("Pin", (), {"value": lambda self, v: None})()
        panel.dc = type("Pin", (), {"value": lambda self, v: None})()
        panel.spi = type("SPI", (), {"write": lambda self, data: None})()
        panel.buf = bytearray(b"01234567")
        panel._osd_buf = bytearray(b"ABCD")
        panel._bottom = bytes(4)
        panel._render_osd = lambda: None
        panel._clock = FakeClock()
        writes = []
        panel.spi.write = lambda data: writes.append(bytes(data))
        panel.mostrar()
        self.assertIn((0x2B, b"\x00\x00\x01\x3f"), seen)
        self.assertEqual(b"".join(writes), b"\x2cABCD01234567\x00\x00\x00\x00")

    def test_display_portrait_setup_is_not_mirrored(self):
        import inspect
        init = inspect.getsource(b.Tela.__init__)
        self.assertIn('self.cmd(0x36, b"\\x48")', init)
        self.assertIn('self.cmd(0x21)', init)
        self.assertNotIn('self.cmd(0x20)', init)

    def test_runtime_inversion_control(self):
        panel = object.__new__(b.Tela)
        sent = []
        panel.cmd = lambda code: sent.append(code)
        panel.set_inversion(True)
        panel.set_inversion(False)
        self.assertEqual(sent, [0x21, 0x20])

    def test_background_reuse_and_invalidation(self):
        clock = FakeClock()
        panel = object.__new__(b.Tela)
        panel._clock = clock
        panel.buf = bytearray(240 * 284 * 2)
        panel._background_buf = bytearray(240 * 284 * 2)
        panel._background_fb = object()
        panel._background_stamp = None
        panel._background_phase = None
        panel._background_ground = None
        class Drawing:
            fb = None
            sky_count = ground_count = 0
            def usar(self, fb): self.fb = fb
            def ceu(self, ph, h, now, w):
                self.sky_count += 1
                panel._background_buf[0] = self.sky_count
            def chao(self, ph, now): self.ground_count += 1
        d = Drawing()
        phase = {}
        panel.fb = object()
        panel.draw_cached_background(d, phase, 12, 0, None)
        self.assertEqual((d.sky_count, d.ground_count, panel.buf[0]), (1, 1, 1))
        self.assertIs(d.fb, panel.fb)
        panel.draw_cached_background(d, phase, 12, 200, None)
        self.assertEqual((d.sky_count, d.ground_count), (1, 1))
        panel.draw_cached_background(d, phase, 12, 401, None)
        self.assertEqual(d.sky_count, 2)
        panel.draw_cached_background(d, phase, 12, 402, None, with_ground=False)
        self.assertEqual((d.sky_count, d.ground_count), (3, 2))

    def test_full_panel_bands(self):
        self.assertEqual(b.OSD_H, 18)
        self.assertEqual(b.PANEL_H, 320)
        self.assertEqual(b.W * b.OSD_H * 2 + b.W * b.H * 2 +
                         b.W * (b.PANEL_H - b.OSD_H - b.H) * 2,
                         240 * 320 * 2)

    def test_osd_measures_completed_frames_and_board_frequency(self):
        class TextBuffer:
            def __init__(self): self.labels = []
            def fill(self, value): self.labels.clear()
            def text(self, value, x, y, color): self.labels.append(value)
        panel = object.__new__(b.Tela)
        panel._clock = FakeClock()
        panel._frame_started = 0
        panel._frame_count = 0
        panel.fps_x10 = 0
        panel.draw_ms = 43
        panel.tx_ms = 30
        panel.touch_hz = 0
        panel._touch_reads = 30
        panel.cpu_mhz = 240
        panel.osd_enabled = True
        panel._osd_fb = TextBuffer()
        for i in range(21):
            panel._clock.n = i * 50
            panel._render_osd()
        self.assertGreater(panel.fps_x10, 190)
        self.assertLess(panel.fps_x10, 230)
        self.assertIn("C240 S40 T30", panel._osd_fb.labels[0])
        self.assertIn("DRAW 43ms TX 30ms", panel._osd_fb.labels[1])
        panel.osd_enabled = False
        panel._render_osd()
        self.assertEqual(panel._osd_fb.labels, [])

    def test_shared_i2c_guard_prevents_touch_codec_overlap(self):
        class AuditLock:
            held = False
            calls = 0
            def acquire(self):
                self.assert_free()
                self.held = True
                self.calls += 1
            def release(self):
                assert self.held
                self.held = False
            def assert_free(self):
                assert not self.held
        lock = AuditLock()
        class Raw:
            def readfrom_mem(self, addr, reg, n):
                assert lock.held
                return b"\\x83"
            def writeto_mem(self, addr, reg, data):
                assert lock.held
                return None
        bus = b.SerializedI2C(Raw(), lock)
        self.assertEqual(bus.readfrom_mem(0x18, 0xFD, 1), b"\\x83")
        bus.writeto_mem(0x18, 0x31, b"\\x60")
        self.assertEqual(lock.calls, 2)
        self.assertFalse(lock.held)

    def test_touch_dropouts_do_not_break_swipes(self):
        clock = FakeClock()
        touch = object.__new__(b.Toque)
        touch.i2c = I2C(b"\x01\x00\x1e\x00\x28")
        touch.clock = clock
        touch._last_point = None
        touch._last_seen_ms = 0
        self.assertEqual(touch.ler(), (30,22))
        touch.i2c = I2C(b"\x00\x00\x00\x00\x00")
        clock.n = 50
        self.assertEqual(touch.ler(), (30,22))
        clock.n = 70
        self.assertIsNone(touch.ler())

    def test_mirror_orientation_is_reversible(self):
        panel = object.__new__(b.Tela)
        sent = []
        panel.cmd = lambda op, data=b"": sent.append((op, data))
        panel.mirror_x = False
        panel.set_mirror(True)
        panel.set_mirror(False)
        self.assertEqual(sent, [(0x36, b"\x08"), (0x36, b"\x48")])
        self.assertFalse(panel.mirror_x)

    def test_touch_x_mirror_diagnostic(self):
        clock = FakeClock()
        t = object.__new__(b.Toque)
        t.clock, t.mirror_x = clock, True
        t._last_point, t._last_seen_ms = None, 0
        t.i2c = I2C(b"\x01\x00\x1e\x00\x28")
        self.assertEqual(t.ler(), (209,22))

    def test_viewport(self):
        self.assertEqual((b.W,b.H,b.Y0),(240,284,18))
        self.assertEqual(b.to_game(239,301),(239,283))
        self.assertIsNone(b.to_game(0,302))
        self.assertIsNone(b.to_game(10,17))
    def test_touch(self):
        t=object.__new__(b.Toque)
        t.i2c=I2C(b"\x01\x00\x1e\x00\x28")
        self.assertEqual(t.ler(),(30,22))
        t.i2c=I2C(b"\x01\x40\x1e\x00\x28")
        self.assertIsNone(t.ler())
    def test_clock_is_not_real(self):
        f=FakeClock()
        c=b.Relogio(f)
        self.assertEqual(c.epoch(),0)
        self.assertEqual(c.ler(),(2026,1,1,12,0,0))
        f.n=60000
        self.assertEqual(c.ler(),(2026,1,1,12,1,0))
    def test_no_phantom_sensors(self):
        self.assertEqual(b.Movimento().forca_g(),1.)
        s=b.SomDesligado()
        s.ligado=True
        self.assertFalse(s.ligado)
        self.assertEqual(s.volume_mic(),0)

if __name__=="__main__":
    unittest.main()
