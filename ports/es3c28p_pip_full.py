"""Dedicated ES3C28P Pip-KeyPet C experience, independent of Capigoshi Zoo.

C owns native pet state, eye raster and synthesized voice. Python provides the
minimal hardware shell (LCD, FT6336, ES8311, verified native save file).
No Capigoshi egg, lifecycle, game mode or character switch is involved.
"""
import gc
import time

from zoo.pip.game import open_pip
from zoo.pip.eyes import pose_for
from ports.es3c28p_home import _rgb, _text

BG = _rgb(19, 18, 30)
BODY = _rgb(43, 41, 79)
RIM = _rgb(79, 74, 120)
BUTTON = _rgb(81, 69, 108)
LIGHT = _rgb(255, 239, 230)
ACCENT = _rgb(244, 139, 173)
EYE_W, EYE_H = 144, 88
EYE_X, EYE_Y = 48, 65
SAVE_INTERVAL_MS = 60000
FRAME_INTERVAL_MS = 65


def render(fb, native, eye_tile, snapshot, now_ms, selected=False):
    """The actual eyes are rasterized by the upstream Pip C renderer."""
    fb.fill(BG)
    fb.fill_rect(0, 0, 240, 33, BUTTON)
    _text(fb, "ПИП · C-ЯДРО", 18, 7, LIGHT)
    # Decorative dark silhouette, not the Zoo/Capigoshi character renderer.
    fb.ellipse(120, 157, 83, 91, RIM, True)
    fb.ellipse(120, 158, 78, 86, BODY, True)
    mood = snapshot["mood"]
    pose = pose_for("normal", mood, now_ms)
    native.eyes_draw_into(eye_tile[0], EYE_W, EYE_H, pose, True)
    fb.blit(eye_tile[1], EYE_X, EYE_Y, 0)
    if selected:
        fb.ellipse(120, 188, 8, 6, ACCENT, True)
    fb.fill_rect(9, 222, 69, 26, BUTTON)
    fb.fill_rect(85, 222, 69, 26, BUTTON)
    fb.fill_rect(161, 222, 69, 26, BUTTON)
    _text(fb, "Еда", 24, 226, LIGHT)
    _text(fb, "Игра", 94, 226, LIGHT)
    _text(fb, "Домой", 169, 226, LIGHT)
    _text(fb, "C-мозг / C-глаза / C-голос", 10, 260, LIGHT)


def control(x, y):
    """Touch areas, using the same 240x284 logical coordinates as Home."""
    if 222 <= y < 250:
        if 9 <= x < 78:
            return "feed"
        if 85 <= x < 154:
            return "play"
        if 161 <= x < 230:
            return "home"
    if 40 <= y < 216 and 20 <= x < 220:
        return "stroke"
    return None


def run(profile, *, clock=time, native=None, session_factory=open_pip):
    if profile.profile_id != "ips-28-es3c28p":
        raise RuntimeError("Нативный Пип рассчитан только на ES3C28P")
    if native is None:
        import pip_native as native
    if not all(callable(getattr(native, name, None)) for name in
               ("eyes_draw_into", "voice_render_into", "status", "event")):
        raise RuntimeError("C-движок Пипа отсутствует в прошивке")
    epoch = profile.relogio.epoch()
    if not epoch:
        raise RuntimeError("Для Пипа требуется исправное время RTC")
    session = session_factory("pip", epoch, enabled=True)
    if session is None:
        raise RuntimeError("Пип C: состояние недоступно; сохранение не изменено")
    import framebuf
    data = bytearray(EYE_W * EYE_H * 2)
    tile = (data, framebuf.FrameBuffer(data, EYE_W, EYE_H, framebuf.RGB565))
    last_save = clock.ticks_ms()
    last_status = last_save
    last_frame = last_save - FRAME_INTERVAL_MS
    pressed = None
    touched = None
    reaction_until = last_save
    result = False
    try:
        # The amplifier is explicitly managed by Home. Never force it on.
        if getattr(profile.som, "ligado", False):
            profile.som.play_pip("happy")
        snapshot = session.status()
        if snapshot is None:
            raise RuntimeError("C-движок не вернул состояние Пипа")
        while True:
            now = clock.ticks_ms()
            if clock.ticks_diff(now, last_status) >= 1000:
                epoch = profile.relogio.epoch()
                if epoch:
                    snapshot = session.tick(epoch)
                    if snapshot is None:
                        raise RuntimeError("C-движок Пипа остановился")
                last_status = now
            if clock.ticks_diff(now, last_frame) >= FRAME_INTERVAL_MS:
                render(profile.tela.fb, native, tile, snapshot, now,
                       clock.ticks_diff(reaction_until, now) > 0)
                profile.tela.mostrar()
                last_frame = now
            if getattr(profile.som, "ligado", False):
                profile.som.atualizar()
            position = profile.toque.ler()
            if position is not None:
                if pressed is None:
                    pressed = position
                touched = position
            elif pressed is not None:
                action = control(*(touched or pressed))
                pressed = touched = None
                if action == "home":
                    result = True
                    break
                if action:
                    session.event(action, profile.relogio.epoch())
                    # A native event may legitimately return no transient mood.
                    # The verified C status is the authoritative state.
                    snapshot = session.status()
                    if snapshot is None:
                        raise RuntimeError("Нативный Пип не обработал действие: " + action)
                    reaction_until = clock.ticks_add(now, 850)
                    sound = {"feed": "nom", "play": "happy", "stroke": "purr"}[action]
                    if getattr(profile.som, "ligado", False):
                        profile.som.play_pip(sound)
            if clock.ticks_diff(now, last_save) >= SAVE_INTERVAL_MS:
                if not session.flush():
                    raise RuntimeError("Не удалось сохранить C-состояние Пипа")
                last_save = now
                gc.collect()
            clock.sleep_ms(12)
    finally:
        if not session.flush():
            print("Пип C: сохранение не подтверждено")
            result = False
        session.close()
    if not result:
        raise RuntimeError("Нативный Пип: выход без подтверждённого сохранения")
    return None
