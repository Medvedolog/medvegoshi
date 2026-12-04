"""ES3C28P touch home. Shared Zoo and game engines; no second game main.
Factory image loads this module from main.py. Wi-Fi setup is explicit.
"""
import gc
import time
from ports import v1_menu_font as ui_font
from ports.es3c28p_audio import (VOLUME_REGS, DEFAULT_VOLUME_STEP,
                                load_volume_step, save_volume_step)


def _rgb(r, g, b):
    """RGB888 to little-endian framebuf halfword, big-endian LCD wire bytes.

    Match hw.cor() without importing hardware on the host. Never write bare
    0xRRGGBB-derived RGB565 words directly into the game framebuffer.
    """
    c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    return ((c & 255) << 8) | (c >> 8)


PAPER = _rgb(255, 247, 232)
INK = _rgb(40, 30, 40)
CREAM = _rgb(255, 247, 232)
TRAY = _rgb(52, 42, 54)
TRAY_BUTTON = _rgb(86, 72, 92)
ACCENT = _rgb(242, 140, 90)
RED = _rgb(226, 75, 74)
GREEN = _rgb(46, 176, 96)
BLUE = _rgb(58, 138, 232)

# Only implemented destinations are clickable. The microphone stays N/A.
# ES3C28P-specific QR. Keep the legacy IPS portal and its QR unchanged.
# WIFI:T:nopass;S:MedveGoshi;;, QR version 2 / ECC-L, 25x25.
_ES3_QR = (0x1fd0f7f, 0x1053941, 0x175965d, 0x175cd5d, 0x174dd5d, 0x105c841, 0x1fd557f, 0x4100, 0x19c632f, 0xd23a99, 0x115feb8, 0x2a81b4, 0x1f621e0, 0x1b87d15, 0x143694, 0x3ae53d, 0x1edfbff, 0x1af17, 0x1fcad58, 0x105a716, 0x17571fa, 0x17467eb, 0x1747f6e, 0x105449e, 0x1fd02af)


def configure_wifi_portal(portal):
    portal.REDE = "MedveGoshi"
    portal.QR = _ES3_QR
    portal.PASSO_1 = ("1. Наведи камеру", "телефона на QR",
                      "> сеть: MedveGoshi", "BOOT: выход")


HOME = ("Играть", "Питомцы", "Игры", "Wi-Fi", "Диагностика", "Настройки")
MODES = (("pet", "Забота"), ("companion", "Сам"), ("explore", "Гуляшки"))
TESTS = ("Экран", "Сенсор", "Память", "Питание", "Звук", "Микрофон", "microSD")
GAMES = ("Прогулка", "Лови звёзды", "Ловкие лапы")


def _text(fb, text, x, y, color, scale=1):
    """Render the *same* proportional Noto Sans Bold font as AMOLED V1.

    The font accepts native RGB565 wire-ordered framebuf colors and blends its
    2-bit antialiasing into the existing background. Both sizes are prepacked.
    """
    s = str(text)
    size = 2 if scale == 2 else 1
    # Fit labels into 220 pixels without touching existing Zoo identifiers.
    while s and ui_font.measure(s, size) > 220:
        s = s[:-1]
    if s:
        ui_font.draw(fb, s, int(x), int(y), color, size)


def _line(fb, label, y, selected=False, height=32):
    bg = ACCENT if selected else TRAY_BUTTON
    fg = INK if selected else CREAM
    fb.fill_rect(12, y, 216, height, bg)
    if not selected:
        fb.fill_rect(12, y, 4, height, ACCENT)
    _text(fb, label, 23, y + (height - ui_font.height()) // 2, fg)


def _back(fb):
    fb.fill_rect(8, 252, 224, 29, TRAY)
    _text(fb, "< Назад", 22, 256, CREAM)


def hit_row(x, y, count, top=41, stride=35):
    if not 12 <= x < 228:
        return None
    if y < top:
        return None
    row, offset = divmod(y - top, stride)
    return row if row < count and offset < 32 else None


class Home:
    def __init__(self, profile, clock=time):
        self.p = profile
        self.clock = clock
        self.fb = profile.tela.fb
        self.page = "home"
        self.pet_idx = 0
        self.selected_pet = None
        self.selected_mode = "pet"
        self.pip_native_opt_in = True  # Explicit button in Zoo, not legacy config default
        self.notice = ""
        self.audio_opt_in = False
        self.audio_error = None
        self.volume_step = load_volume_step()
        self.press = False
        self.down = None
        self.last_touched = None
        self.touch_point = None
        self.touch_redraw_ms = self.clock.ticks_ms() if hasattr(self.clock, "ticks_ms") else 0

    def _title(self, title):
        fb = self.fb
        fb.fill(PAPER)
        fb.fill_rect(0, 0, 240, 36, TRAY)
        fb.fill_rect(0, 36, 240, 3, ACCENT)
        size = 2 if ui_font.measure(title, 2) <= 228 else 1
        tw = ui_font.measure(title, size)
        _text(fb, title, (240 - tw) // 2,
              (36 - ui_font.height(size)) // 2, CREAM, size)

    def draw(self):
        from zoo import registry
        self._title("МЕДВЕГОШИ")
        p = self.page
        if p == "home":
            for i, label in enumerate(HOME):
                _line(self.fb, label, 41 + i * 35)
            if self.audio_error:
                _text(self.fb, "Аудио: ошибка", 14, 255, RED)
        elif p == "pets":
            ids = registry.ELENCO
            if ids:
                self.pet_idx %= len(ids)
                key = ids[self.pet_idx]
                _text(self.fb, "Выбор друга:", 20, 55, INK)
                # Current candidate gets an unambiguous selection state on tap.
                selected = self.selected_pet == key
                if selected:
                    self.fb.fill_rect(12, 86, 216, 39, ACCENT)
                    self.fb.fill_rect(12, 86, 4, 39, CREAM)
                _text(self.fb, registry.NOMES.get(key, key), 20, 94,
                      INK, 2)
                _line(self.fb, "< Предыдущий", 156)
                _line(self.fb, "> Следующий", 194)
                if key == "pip":
                    _text(self.fb, "Коснись имени: играть", 12, 130, INK)
                    # A separate explicit tap selects Pip's native C life
                    # engine. It requires real time + an initialized RTC.
                    self.fb.fill_rect(12, 228, 216, 23, ACCENT)
                    _text(self.fb, "Пип C-ядро: " + (
                        "ВКЛ" if self.pip_native_opt_in else "ВЫКЛ"),
                        19, 229, INK)
                else:
                    _text(self.fb, "Коснись имени: играть", 12, 130, INK)
        elif p == "modes":
            for i, (mode, label) in enumerate(MODES):
                _line(self.fb, label, 52 + i * 45, mode == self.selected_mode)
            _text(self.fb, "Выбери режим", 12, 200, INK)
        elif p == "games":
            for i, label in enumerate(GAMES):
                _line(self.fb, label, 52 + i * 45)
        elif p == "tests":
            for i, label in enumerate(TESTS):
                _line(self.fb, label, 41 + i * 30, height=29)
        elif p == "settings":
            for i, label in enumerate(("Звук: "+("вкл" if self.audio_opt_in else "выкл"),
                                       "Громкость", "Wi-Fi: настройки",
                                       "Сведения о плате",
                                       "OSD FPS: "+("вкл" if self.p.tela.osd_enabled else "выкл"))):
                _line(self.fb, label, 49+i*42)
            # Volume occupies its own row with two large touch targets.
            # No extra rows: the back button remains unobstructed.
            self.fb.fill_rect(118, 93, 30, 28, ACCENT)
            _text(self.fb, "-", 128, 97, INK)
            _text(self.fb, "%d%%" % ((self.volume_step+1)*20),
                  151, 97, CREAM)
            self.fb.fill_rect(192, 93, 30, 28, ACCENT)
            _text(self.fb, "+", 200, 97, INK)
        elif p == "info":
            for i, label in enumerate(("LCDWIKI ES3C28P", "ILI9341 240x320",
                                       "ESP32-S3 16MB/8MB", "Тач: подтверждён")):
                _text(self.fb, label, 16, 54+i*27, INK)
        elif p == "test_touch":
            _text(self.fb, "Сенсор: веди палец", 12, 52, INK)
            _text(self.fb, "Проверь левый и правый край", 12, 85, INK)
            _text(self.fb, "Тап ниже: отразить X", 12, 209, INK)
            _text(self.fb, "X flip: "+("ДА" if self.p.toque.mirror_x else "НЕТ"),
                  12, 232, INK)
            if self.touch_point is not None:
                x, y = self.touch_point
                _text(self.fb, "X=%d  Y=%d" % (x, y), 12, 128, INK)
                self.fb.line(max(0, x-10), y, min(239, x+10), y, RED)
                self.fb.line(x, max(0, y-10), x, min(283, y+10), RED)
            else:
                _text(self.fb, "Коснись экрана", 12, 128, INK)
        elif p == "result":
            _text(self.fb, self.notice[:26], 12, 87, INK)
        elif p == "test_screen":
            # Full 240x284 logical viewport color bars (ends ignored by touch).
            self.fb.fill_rect(0, 0, 80, 252, RED)
            self.fb.fill_rect(80, 0, 80, 252, GREEN)
            self.fb.fill_rect(160, 0, 80, 252, BLUE)
            _text(self.fb, "RGB565", 85, 202, INK)
            _text(self.fb, "Тап: зеркальный LCD", 8, 226, INK)
            _text(self.fb, "MX: "+("on" if self.p.tela.mirror_x else "off"),
                  8, 203, INK)
        if p != "home":
            _back(self.fb)
        self.p.tela.mostrar()

    def _launch_feedback(self, mode=None):
        """Show the selected mode/pet before the blocking game launcher."""
        self.draw()
        # One short, deliberate visual acknowledgment; not a per-frame sleep.
        (self.clock.sleep_ms(140) if hasattr(self.clock, 'sleep_ms')
         else self.clock.sleep(0.14))
        self._launch(mode)

    def _launch(self, mode=None):
        from ports import es3c28p_launch
        # The launcher keeps the same HAL instance; returning from the game's
        # 'Home' action keeps persistent slots, not a second copy of the game.
        es3c28p_launch.run_with_profile(
            self.p, mode=mode or self.selected_mode,
            pet=self.selected_pet, allow_wifi=True,
            pip_native=(self.pip_native_opt_in
                        if self.selected_pet == "pip" else None))
        # Shared game can toggle "Звук/Тихо". Reflect the actual audio
        # state when returning to the hardware home, not stale UI state.
        self.audio_opt_in = bool(getattr(self.p.som, "ligado", False))
        self.page = "home"
        self.selected_pet = None

    def _set_audio(self, enable, *, show_error=True):
        """Default-on speaker, never fail device boot if codec/I2S is absent."""
        if enable == self.audio_opt_in:
            return self.audio_opt_in
        if enable:
            try:
                from ports.es3c28p_audio import make_audio
                sound = make_audio(self.p.i2c,
                                   volume=VOLUME_REGS[self.volume_step])
            except Exception as exc:
                self.audio_error = type(exc).__name__ + ": " + str(exc)
                print("ES3C28P speaker setup failed:", self.audio_error)
                if show_error:
                    self.notice = "Аудио: ошибка, см. USB"
                    self.page = "result"
                return False
            old = self.p.som
            self.p.som = sound
            old.close()
            self.p.capabilities["audio"] = True
            self.audio_opt_in = True
            self.audio_error = None
            return True
        self.p.som.close()
        from ports.es3c28p import SomDesligado
        self.p.som = SomDesligado()
        self.p.capabilities["audio"] = False
        self.audio_opt_in = False
        return False

    def _change_volume(self, delta):
        """Touch adjustment applies immediately, even while the game is paused."""
        index = max(0, min(len(VOLUME_REGS)-1, self.volume_step + delta))
        if index == self.volume_step:
            return
        if self.audio_opt_in:
            try:
                self.p.som.set_volume(VOLUME_REGS[index])
            except Exception as exc:
                self.audio_error = type(exc).__name__ + ": " + str(exc)
                print("ES3C28P volume update failed:", self.audio_error)
                self._set_audio(False)
                self.page = "result"
                self.notice = "Громкость: ошибка"
                return
        self.volume_step = index
        if not save_volume_step(index):
            print("ES3C28P: volume changed but not saved")

    def _wifi(self):
        import portal
        configure_wifi_portal(portal)
        import desenho as d
        import machine
        d.usar(self.fb)
        d.usar_fonte_porta(self.p.tela.typography)
        try:
            if portal.abrir(self.p.tela, self.p.botao):
                machine.reset()
        finally:
            self.page = "home"

    def _test(self, row):
        if row == 0:
            self.page = "test_screen"
            return
        if row == 1:
            self.page = "test_touch"
            self.touch_point = None
            return
        elif row == 2:
            self.notice = "Своб RAM: %s" % gc.mem_free()
        elif row == 3:
            try:
                self.notice = "Аккум: %.2f V" % self.p.bateria.voltage_v()
            except Exception:
                self.notice = "Питание: нет данных"
        elif row == 4:
            try:
                from ports.es3c28p_audio import codec_status
                print("ES3C28P ES8311 diagnostic:",
                      codec_status(self.p.i2c, self.p.som if self.audio_opt_in else None))
            except Exception as exc:
                print("ES3C28P diagnostic access failed:", exc)
            if not self.audio_opt_in:
                self.notice = "Звук: " + ("ошибка, см. USB" if self.audio_error else "выключен")
            else:
                try:
                    # A sustained 800ms 880Hz signal distinguishes usable
                    # PCM output from a brief PA on/off click. Bounded timeout.
                    if not self.p.som.tocar("diagnostico"):
                        raise RuntimeError("ES8311 rejected diagnostic tone")
                    for _ in range(90):  # up to 1.8 sec (warmup + 800ms + drain)
                        self.p.som.atualizar()
                        if not self.p.som.available:
                            raise RuntimeError(getattr(self.p.som, "last_error", None)
                                               or "I2S stream closed")
                        if not self.p.som.busy:
                            break
                        self.clock.sleep_ms(20)
                    if self.p.som.busy:
                        raise RuntimeError("I2S DMA stalled / no playback progress")
                    # DMA accepted a tone, but that cannot certify clean
                    # acoustic output. Expose feeder timing to catch stalls.
                    gaps = getattr(self.p.som, "service_delays_64ms", 0)
                    max_gap = getattr(self.p.som, "max_service_gap_ms", 0)
                    print("ES3C28P 880Hz 800ms tone playback done; "
                          "feeder gaps >64ms:", gaps, "max gap ms:", max_gap)
                    if gaps:
                        self.notice = "Звук: провалы потока, см. USB"
                    else:
                        self.notice = "Тон 880 Гц: выведен"
                except Exception as exc:
                    self.audio_error = type(exc).__name__ + ": " + str(exc)
                    print("ES3C28P speaker diagnostic:", self.audio_error)
                    self.notice = "Звук: ошибка, см. USB"
                    if not self.p.som.available:
                        self._set_audio(False)
        elif row == 5:
            self.notice = "Микрофон: пока Н/Д"
        elif row == 6:
            try:
                from ports.es3c28p import read_sd_sector
                block = read_sd_sector()
                self.notice = "microSD: %d B" % len(block)
            except Exception as e:
                print("SD diagnostic:", e)
                self.notice = "microSD: нет ответа"
        self.page = "result"

    def choose(self, x, y):
        p = self.page
        if p != "home" and y >= 252:
            self.page = "home" if p in ("pets","modes","games","tests","settings") else "tests" if p in ("result","test_screen","test_touch") else "settings"
            return
        if p == "home":
            i = hit_row(x,y,len(HOME))
            if i is None:
                return
            if i == 0:
                self.page = "modes"
            elif i == 1:
                self.page = "pets"
            elif i == 2:
                self.page = "games"
            elif i == 3:
                self._wifi()
            elif i == 4:
                self.page = "tests"
            elif i == 5:
                self.page = "settings"
        elif p == "pets":
            from zoo import registry
            n=len(registry.ELENCO)
            if n:
                if registry.ELENCO[self.pet_idx] == "pip" and 228 <= y < 252:
                    self.pip_native_opt_in = not self.pip_native_opt_in
                elif 156 <= y < 189:
                    self.pet_idx = (self.pet_idx - 1) % n
                elif 194 <= y < 227:
                    self.pet_idx = (self.pet_idx + 1) % n
                elif 80 <= y < 150:
                    self.selected_pet=registry.ELENCO[self.pet_idx]
                    self._launch_feedback()
        elif p == "modes":
            i = hit_row(x,y,len(MODES),top=52,stride=45)
            if i is not None:
                self.selected_mode=MODES[i][0]
                self._launch_feedback()
        elif p == "games":
            i = hit_row(x,y,len(GAMES),top=52,stride=45)
            if i == 0:
                self._launch("explore")
            elif i in (1,2):
                from ports import es3c28p_games
                es3c28p_games.run(self.p, i-1, clock=self.clock)
        elif p == "tests":
            i = hit_row(x,y,len(TESTS),top=41,stride=30)
            if i is not None:
                self._test(i)
        elif p == "test_screen" and 30 <= y < 252:
            # Switch between the two portrait X orientations until reset.
            self.p.tela.set_mirror(not self.p.tela.mirror_x)
        elif p == "test_touch" and 200 <= y < 252:
            # Raw X flip only, never persisted without physical calibration.
            self.p.toque.mirror_x = not self.p.toque.mirror_x
        elif p == "settings":
            i = hit_row(x,y,5,top=49,stride=42)
            if i == 0:
                self._set_audio(not self.audio_opt_in)
            elif i == 1:
                if x < 150:
                    self._change_volume(-1)
                elif x >= 190:
                    self._change_volume(1)
            elif i == 2:
                self._wifi()
            elif i == 3:
                self.page="info"
            elif i == 4:
                self.p.tela.osd_enabled = not self.p.tela.osd_enabled

    def choose_gesture(self, down, last):
        """On the Zoo page a horizontal swipe changes animals.

        A dragged contact on other pages must not accidentally activate the
        button at its initial position.
        """
        if down is None or last is None:
            return
        dx, dy = last[0] - down[0], last[1] - down[1]
        if self.page == "pets" and abs(dx) >= 38 and abs(dx) > abs(dy):
            from zoo import registry
            if registry.ELENCO:
                step = 1 if dx < 0 else -1
                self.pet_idx = (self.pet_idx + step) % len(registry.ELENCO)
            return
        if abs(dx) + abs(dy) > 30:
            return
        self.choose(*down)

    def run(self):
        # The user has confirmed an external speaker is connected.
        # ES8311 + I2S initialises once at boot; the game reuses this profile.
        # Fail-open for UI, fail-closed for the amplifier on audio errors.
        self._set_audio(True, show_error=False)
        if self.audio_opt_in:
            self.p.som.tocar("feliz")  # one short audible boot confirmation
        self.draw()
        while True:
            if self.audio_opt_in:
                self.p.som.atualizar()
                if not self.p.som.available:
                    self.audio_error = getattr(self.p.som, "last_error", None) or "I2S closed"
                    print("ES3C28P speaker failed:", self.audio_error)
                    self._set_audio(False)
                    self.draw()
            touched = self.p.toque.ler()
            # FT6336G misses a few I2C samples during motion. The HAL now
            # preserves the last contact briefly so a drag is not split into
            # phantom taps. Act only on a stable release.
            if touched is not None:
                if not self.press:
                    self.down = touched
                    self.press = True
                self.last_touched = touched
                if self.page == "test_touch":
                    now = self.clock.ticks_ms()
                    if self.clock.ticks_diff(now, self.touch_redraw_ms) >= 100:
                        self.touch_point = touched
                        self.touch_redraw_ms = now
                        self.draw()
            elif self.press:
                self.press = False
                self.choose_gesture(self.down, self.last_touched)
                self.down = self.last_touched = None
                self.draw()
            self.clock.sleep_ms(20)


def run():
    from ports.v1_bundle_guard import verify_files, REQUIRED_PIP
    import pip_native
    if getattr(pip_native, "ABI_VERSION", None) != 1 or not all(
            callable(getattr(pip_native, key, None)) for key in REQUIRED_PIP):
        raise RuntimeError("MedveGoshi firmware/native API mismatch")
    verify_files(getattr(pip_native, "APP_INDEX_SHA256", None),
                 required_entry="es3_game_app.py")
    from ports.es3c28p import create_profile
    profile=create_profile(enabled=True)
    try:
        Home(profile).run()
    finally:
        profile.close()
