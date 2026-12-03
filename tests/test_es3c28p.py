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
        panel.mostrar()
        self.assertIn((0x2B, b"\x00\x12\x01\x2d"), seen)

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
