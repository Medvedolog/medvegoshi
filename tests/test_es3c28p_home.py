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
        self.tela=type("Screen",(),{"fb":FakeFrame(),"osd_enabled":True})()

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
        self.assertEqual(pins(8).number, 8)
        amplifier = pins(46, Pin.OUT, value=0)
        self.assertEqual(amplifier.pin.number, 1)
        self.assertEqual(amplifier.pin.value(), 1)
        amplifier.value(1)
        self.assertEqual(amplifier.pin.value(), 0)
        amplifier.value(0)
        self.assertEqual(amplifier.pin.value(), 1)

    def test_volume_touch_controls_and_live_es8311_gain(self):
        p = Profile()
        h = home.Home(p)
        h.page = "settings"
        h.volume_step = 3
        h.audio_opt_in = True
        calls, saved = [], []
        class Sound:
            def set_volume(self, value): calls.append(value)
        p.som = Sound()
        old_save = home.save_volume_step
        home.save_volume_step = lambda step: saved.append(step) or True
        try:
            h.choose(200, 93)
            self.assertEqual(h.volume_step, 4)
            self.assertEqual(calls, [home.VOLUME_REGS[-1]])
            h.choose(125, 93)
            self.assertEqual(h.volume_step, 3)
            self.assertEqual(calls[-1], home.VOLUME_REGS[3])
            self.assertEqual(saved, [4, 3])
            # Middle of row is merely a label, not a second action.
            h.choose(168, 93)
            self.assertEqual(len(calls), 2)
        finally:
            home.save_volume_step = old_save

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
    def test_osd_toggle_in_settings(self):
        p = Profile()
        h = home.Home(p)
        h.page = "settings"
        h.choose(15, 49+4*42)
        self.assertFalse(p.tela.osd_enabled)
        h.choose(15, 49+4*42)
        self.assertTrue(p.tela.osd_enabled)

    def test_pet_swipe_not_confused_with_tap(self):
        from zoo import registry
        h = home.Home(Profile())
        h.page = "pets"
        old = h.pet_idx
        h.choose_gesture((190, 100), (100, 103))
        self.assertEqual(h.pet_idx, (old+1)%len(registry.ELENCO))
        h.choose_gesture((100, 100), (190, 103))
        self.assertEqual(h.pet_idx, old)
        h.page = "home"
        h.choose_gesture((30, 60), (30, 130))
        self.assertEqual(h.page, "home")  # long drag is not a tap

    def test_touch_diagnostic_opens(self):
        h = home.Home(Profile())
        h.page = "tests"
        h._test(1)
        self.assertEqual(h.page, "test_touch")
        h.choose(15, 252)
        self.assertEqual(h.page, "tests")

    def test_screen_orientation_and_touch_calibration_are_separate(self):
        p = Profile()
        p.tela.mirror_x = False
        p.tela.set_mirror = lambda enabled: setattr(p.tela,"mirror_x",enabled)
        p.toque = type("Touch",(),{"mirror_x":False})()
        h = home.Home(p)
        h.page = "test_screen"
        h.choose(60, 140)
        self.assertTrue(p.tela.mirror_x)
        h.page = "test_touch"
        h.choose(60, 220)
        self.assertTrue(p.toque.mirror_x)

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
