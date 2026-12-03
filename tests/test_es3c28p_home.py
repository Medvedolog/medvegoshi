"""Host-only checks for menu routing; no real machine, Wi-Fi or touch required."""
import unittest
from ports import es3c28p_home as home
from ports import build_es3c28p_factory as factory
from ports.package_es3c28p_app import APP_FILES

class FakeFrame:
    def fill(self,*args): pass
    def fill_rect(self,*args): pass
    def text(self,*args): pass

class Profile:
    def __init__(self):
        self.tela=type("Screen",(),{"fb":FakeFrame()})()

class HomeTests(unittest.TestCase):
    def test_menu_matches_main_palette_and_noto_font(self):
        from ports import v1_menu_font as font
        self.assertIs(home.ui_font, font)
        for (r, g, b) in ((255, 247, 232), (52, 42, 54), (242, 140, 90)):
            raw = home._rgb(r, g, b)
            wire = bytes((raw & 255, raw >> 8))
            canonical = ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3)
            self.assertEqual(wire, canonical.to_bytes(2, "big"))
        self.assertEqual(home.PAPER, home.CREAM)
        self.assertTrue(font.supports("МЕДВЕГОШИ"))
        self.assertTrue(font.supports("Диагностика"))
        self.assertGreater(font.height(), 8)

    def test_audio_is_enabled_by_default_at_boot(self):
        p = Profile()
        h = home.Home(p)
        calls = []
        h._set_audio = lambda enabled, **kwargs: calls.append((enabled, kwargs))
        class StopAfterInit(Exception):
            pass
        def stop():
            raise StopAfterInit()
        h.draw = stop
        with self.assertRaises(StopAfterInit):
            h.run()
        self.assertEqual(calls, [(True, {"show_error": False})])

    def test_es3c28p_audio_gpio_and_active_low_amplifier(self):
        from ports import es3c28p_audio as audio
        class Pin:
            OUT = 1
            def __init__(self, number, mode=None, value=None):
                self.number, self.level = number, value
            def value(self, level=None):
                if level is not None:
                    self.level = level
                return self.level
        class Machine:
            I2S = object()
        Machine.Pin = Pin
        pins = audio.remap(Machine).Pin
        self.assertEqual(pins(9).number, 5)
        self.assertEqual(pins(45).number, 7)
        self.assertEqual(pins(8).number, 6)
        amplifier = pins(46, Pin.OUT, value=0)
        self.assertEqual(amplifier.pin.number, 1)
        self.assertEqual(amplifier.pin.value(), 1)
        amplifier.value(1)
        self.assertEqual(amplifier.pin.value(), 0)
        amplifier.value(0)
        self.assertEqual(amplifier.pin.value(), 1)

    def test_supported_pages(self):
        self.assertEqual(len(home.HOME),6)
        self.assertIn("Wi-Fi",home.HOME)
        self.assertIn("Питомцы",home.HOME)
        self.assertEqual(len(home.GAMES),3)
    def test_hit_rows(self):
        self.assertEqual(home.hit_row(12,41,6),0)
        self.assertEqual(home.hit_row(220,41+35*5,6),5)
        self.assertIsNone(home.hit_row(10,52,6))
    def test_click_mode_and_back(self):
        h=home.Home(Profile())
        h.choose(15,41)
        self.assertEqual(h.page,"modes")
        launches=[]
        h._launch=lambda mode=None: launches.append(mode or h.selected_mode)
        h.choose(16,52+45*2)
        self.assertEqual(launches,["explore"])
        h.choose(15,252)
        self.assertEqual(h.page,"home")
    def test_brand(self):
        portal=type("P",(),{})()
        home.configure_wifi_portal(portal)
        self.assertEqual(portal.REDE,"MedveGoshi")
        self.assertEqual(len(portal.QR),25)
        self.assertTrue(all(x.bit_length()<=25 for x in portal.QR))
    def test_factory_invariants(self):
        self.assertEqual(factory.VFS_OFFSET,0x200000)
        self.assertEqual(factory.VFS_SIZE,0xe00000)
        self.assertEqual(factory.FLASH_SIZE,0x1000000)
        targets=[dst for _,dst in APP_FILES]
        self.assertIn("es3_game_app.py",targets)
        self.assertIn("ports/es3c28p_home.py",targets)
        self.assertNotIn("main.py",targets)

if __name__=="__main__":
    unittest.main()
