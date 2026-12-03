"""ES3C28P touch home. Shared Zoo and game engines; no second game main.
Factory image loads this module from main.py. Wi-Fi setup is explicit.
"""
import gc
import time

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
    """Reuse the project's Cyrillic bitmap font, not ASCII-only fb.text()."""
    import font_ru
    for i, char in enumerate(str(text)[:28]):
        at = x + i * 8 * scale
        if not font_ru.draw_char(fb, char, at, y, color, scale):
            fb.text(char if ord(char) < 128 else "?", at, y, color)


def _line(fb, label, y, selected=False):
    bg = 0x6B4D if selected else 0x3987
    fg = 0xFFFF
    fb.fill_rect(12, y, 216, 32, bg)
    _text(fb, label, 22, y + 11, fg)


def _back(fb):
    fb.fill_rect(8, 252, 224, 29, 0x3186)
    _text(fb, "< Назад", 20, 261, 0xFFFF)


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
        self.notice = ""
        self.audio_opt_in = False
        self.press = False
        self.down = None
        self.back_on_release = False

    def _title(self, title):
        fb = self.fb
        fb.fill(0x1082)
        fb.fill_rect(0, 0, 240, 33, 0x2104)
        _text(fb, title, 12, 12, 0xFFFF)

    def draw(self):
        from zoo import registry
        self._title("МЕДВЕГОШИ")
        p = self.page
        if p == "home":
            for i, label in enumerate(HOME):
                _line(self.fb, label, 41 + i * 35)
        elif p == "pets":
            ids = registry.ELENCO
            if ids:
                self.pet_idx %= len(ids)
                key = ids[self.pet_idx]
                _text(self.fb, "Выбор друга:", 20, 48, 0xFFFF)
                _text(self.fb, registry.NOMES.get(key, key), 20, 95, 0xFFFF, 2)
                _line(self.fb, "< Предыдущий", 156)
                _line(self.fb, "> Следующий", 194)
                _text(self.fb, "Нажми на имя: играть", 12, 137, 0xFFFF)
        elif p == "modes":
            for i, (mode, label) in enumerate(MODES):
                _line(self.fb, label, 52 + i * 45, mode == self.selected_mode)
            _text(self.fb, "Выбери режим", 12, 200, 0xFFFF)
        elif p == "games":
            for i, label in enumerate(GAMES):
                _line(self.fb, label, 52 + i * 45)
        elif p == "tests":
            for i, label in enumerate(TESTS):
                _line(self.fb, label, 37 + i * 30)
        elif p == "settings":
            for i, label in enumerate(("Звук: "+("вкл" if self.audio_opt_in else "выкл"),
                                       "Часы: "+("сеть" if self.p.relogio.epoch() else "условно"),
                                       "Wi-Fi: настройки", "Сведения о плате")):
                _line(self.fb, label, 49+i*42)
        elif p == "info":
            for i, label in enumerate(("ES3C28P (допущение)", "ILI9341 240x320",
                                       "ESP32-S3", "Не тестировано")):
                _text(self.fb, label, 16, 54+i*27, 0xFFFF)
        elif p == "result":
            _text(self.fb, self.notice[:26], 12, 87, 0xFFFF)
        elif p == "test_screen":
            # Full 240x284 logical viewport color bars (ends ignored by touch).
            self.fb.fill_rect(0, 0, 80, 252, 0xF800)
            self.fb.fill_rect(80, 0, 80, 252, 0x07E0)
            self.fb.fill_rect(160, 0, 80, 252, 0x001F)
            _text(self.fb, "RGB565", 85, 235, 0xFFFF)
        if p != "home":
            _back(self.fb)
        self.p.tela.mostrar()

    def _launch(self, mode=None):
        from ports import es3c28p_launch
        # The launcher keeps the same HAL instance; returning from the game's
        # 'Home' action keeps persistent slots, not a second copy of the game.
        es3c28p_launch.run_with_profile(
            self.p, mode=mode or self.selected_mode,
            pet=self.selected_pet, allow_wifi=True)
        self.page = "home"
        self.selected_pet = None

    def _set_audio(self, enable):
        if enable == self.audio_opt_in:
            return
        if enable:
            try:
                from ports.es3c28p_audio import make_audio
                sound = make_audio(self.p.i2c)
            except Exception as exc:
                print("ES3C28P audio unavailable:", exc)
                self.notice = "Аудио: ошибка"
                self.page = "result"
                return
            old = self.p.som
            self.p.som = sound
            old.close()
            self.p.capabilities["audio"] = True
            self.audio_opt_in = True
        else:
            self.p.som.close()
            from ports.es3c28p import SomDesligado
            self.p.som = SomDesligado()
            self.p.capabilities["audio"] = False
            self.audio_opt_in = False

    def _wifi(self):
        import portal
        configure_wifi_portal(portal)
        import desenho as d
        import machine
        d.usar(self.fb)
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
            self.notice = "Сенсор работает: нажато"
        elif row == 2:
            self.notice = "Своб RAM: %s" % gc.mem_free()
        elif row == 3:
            try:
                self.notice = "Аккум: %.2f V" % self.p.bateria.voltage_v()
            except Exception:
                self.notice = "Питание: нет данных"
        elif row == 4:
            if not self.audio_opt_in:
                self.notice = "Сначала вкл звук"
            else:
                try:
                    self.p.som.tocar("feliz")
                    for _ in range(60):
                        self.p.som.atualizar()
                        self.clock.sleep_ms(20)
                    self.notice = "Тест запущен, проверь слух"
                except Exception as e:
                    print("Audio diagnostic:", e)
                    self.notice = "Звук: ошибка"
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
            self.page = "home" if p in ("pets","modes","games","tests","settings") else "tests" if p in ("result","test_screen") else "settings"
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
                if 156 <= y < 189:
                    self.pet_idx = (self.pet_idx - 1) % n
                elif 194 <= y < 227:
                    self.pet_idx = (self.pet_idx + 1) % n
                elif 80 <= y < 150:
                    self.selected_pet=registry.ELENCO[self.pet_idx]
                    self._launch()
        elif p == "modes":
            i = hit_row(x,y,len(MODES),top=52,stride=45)
            if i is not None:
                self.selected_mode=MODES[i][0]
                self._launch()
        elif p == "games":
            i = hit_row(x,y,len(GAMES),top=52,stride=45)
            if i == 0:
                self._launch("explore")
            elif i in (1,2):
                from ports import es3c28p_games
                es3c28p_games.run(self.p, i-1, clock=self.clock)
        elif p == "tests":
            i = hit_row(x,y,len(TESTS),top=37,stride=30)
            if i is not None:
                self._test(i)
        elif p == "settings":
            i = hit_row(x,y,4,top=49,stride=42)
            if i == 0:
                self._set_audio(not self.audio_opt_in)
            elif i == 2:
                self._wifi()
            elif i == 3:
                self.page="info"

    def run(self):
        self.draw()
        last = self.clock.ticks_ms()
        while True:
            touched = self.p.toque.ler()
            # Debounce: one action per touch, no long hold repeats.
            if touched is not None:
                if not self.press:
                    self.down=touched
                    self.press=True
                    last=self.clock.ticks_ms()
            elif self.press:
                self.press=False
                if self.down is not None:
                    self.choose(*self.down)
                self.down=None
                self.draw()
            self.clock.sleep_ms(25)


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
