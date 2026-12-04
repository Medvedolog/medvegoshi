"""LCDWIKI ES3C28P hardware-identified ESP32-S3 profile.

The owner confirmed working 240x320 SPI IPS and correct touch coordinates.
Audio playback is still in physical validation.
"""
import time
PROFILE_ID = "ips-28-es3c28p"
W, H, Y0 = 240, 284, 18
PANEL_H = 320
SPI_HZ = 40_000_000
OSD_H = Y0
TOUCH_GAP_MS = 70  # preserve an active contact across brief FT6336 I2C dropouts
BACKGROUND_CACHE_MS = 400  # redraw animated sky at 2.5 Hz, pet at full frame rate
LCD_PINS = (12, 11, 10, 46, 45)  # CLK MOSI CS DC BL
TOUCH = 0x38
AUDIO = 0x18
SD_PINS = (38, 40, 39, 41, 48, 47)
def to_game(x, y):
    return (x, y-Y0) if 0 <= x < W and Y0 <= y < Y0+H else None

def sleep_ms(clock, n):
    if hasattr(clock, "sleep_ms"):
        clock.sleep_ms(n)
    else:
        clock.sleep(n / 1000)

class Tela:
    def __init__(self, machine, framebuf, clock=time):
        Pin = machine.Pin
        self.spi = machine.SPI(1, baudrate=SPI_HZ, polarity=0, phase=0,
                               sck=Pin(12), mosi=Pin(11))
        self.cs = Pin(10, Pin.OUT, value=1)
        self.dc = Pin(46, Pin.OUT, value=0)
        self.bl = machine.PWM(Pin(45), freq=2000, duty_u16=0)
        self.buf = bytearray(W*H*2)
        self.fb = framebuf.FrameBuffer(self.buf, W, H, framebuf.RGB565)
        # Reusable 136 KiB static scene in PSRAM-capable MicroPython heap.
        # Full-resolution copy is in C, unlike a per-primitive Python redraw.
        self._background_buf = bytearray(W*H*2)
        self._background_fb = framebuf.FrameBuffer(
            self._background_buf, W, H, framebuf.RGB565)
        self._background_stamp = None
        self._background_phase = None
        self._background_ground = None
        self._menu_backdrop_active = False
        self._menu_idle_key = None
        self._menu_idle_at = 0
        from ports.es3c28p_typography import Typography
        self.typography = Typography(self.fb, self.buf)
        self.menu_text = self.typography.draw
        self.menu_notice = self.typography.notice
        self.scene_text = self.typography.draw
        self.scene_metrics = self.typography.metrics
        self.scene_cover = lambda _y: None
        # 18px diagnostic strip and 18px bottom clearance. These two bands
        # are physically transmitted on EVERY frame, rather than inheriting
        # stale pixels from the prior application/bootloader.
        self._osd_buf = bytearray(W * OSD_H * 2)
        self._osd_fb = framebuf.FrameBuffer(
            self._osd_buf, W, OSD_H, framebuf.RGB565)
        self._bottom = bytes(W * (PANEL_H - Y0 - H) * 2)
        # Reuse the same 4096-byte DMA chunks every frame. The old loop
        # allocated ~40 new memoryview slices per 240x320 SPI transfer.
        self._tx_chunks = tuple(
            view[i:i + 4096]
            for payload in (self._osd_buf, self.buf, self._bottom)
            for view in (memoryview(payload),)
            for i in range(0, len(view), 4096)
        )
        self.osd_enabled = True
        self._clock = clock
        self._frame_started = clock.ticks_ms()
        self._frame_count = 0
        self.fps_x10 = 0
        self.touch_hz = 0
        self.logic_ms = 0
        self.draw_ms = 0
        self.tx_ms = 0
        self.gc_ms = 0
        self._touch_reads = 0
        self.mirror_x = False
        try:
            self.cpu_mhz = machine.freq() // 1_000_000
        except (AttributeError, OSError):
            self.cpu_mhz = 0
        self.cmd(0x01)
        sleep_ms(clock, 150)
        self.cmd(0x11)
        sleep_ms(clock, 120)
        self.cmd(0x3A, b"\x55")
        # Hardware feedback: the previous 0x08 reflected every label horizontally.
        # MX corrects portrait X direction; keep the board's BGR panel bit.
        self.cmd(0x36, b"\x48")
        # LCDWIKI ILI9341V IPS vendor sequence requires INVON (0x21).
        # The observed cyan/magenta UI was caused by wrong framebuffer byte
        # order, not evidence that the panel needs inversion disabled.
        self.cmd(0x21)
        self.cmd(0x13)
        self.cmd(0x29)
        sleep_ms(clock, 30)
        self.brilho(70)
    def cmd(self, command, payload=b""):
        self.cs.value(0)
        try:
            self.dc.value(0)
            self.spi.write(bytes((command,)))
            if payload:
                self.dc.value(1)
                self.spi.write(payload)
        finally:
            self.cs.value(1)
    def set_inversion(self, enabled):
        """Diagnostic-only ILI9341 pixel polarity switch without a reboot."""
        self.cmd(0x21 if enabled else 0x20)

    def set_mirror(self, enabled):
        """Switch portrait X addressing for hardware calibration (volatile)."""
        self.mirror_x = bool(enabled)
        self.cmd(0x36, b"\x08" if self.mirror_x else b"\x48")

    def brilho(self, percent):
        self.bl.duty_u16(max(0, min(100, int(percent)))*65535//100)
    def draw_cached_background(self, drawing, phase, hour, now, weather,
                               with_ground=True):
        """Game-only cached scene with a bounded 400ms sky animation cadence.

        Cache invalidates on phase change or switch into/out of exploration.
        Caller guarantees the active framebuffer is the main game fb.
        Dynamic animals/animations are never cached.
        """
        if (self._background_stamp is None or
                self._clock.ticks_diff(now, self._background_stamp) >= BACKGROUND_CACHE_MS or
                phase is not self._background_phase or
                with_ground != self._background_ground):
            drawing.usar(self._background_fb)
            try:
                drawing.ceu(phase, hour, now, weather)
                if with_ground:
                    drawing.chao(phase, now)
            finally:
                drawing.usar(self.fb)
            self._background_stamp = now
            self._background_phase = phase
            self._background_ground = with_ground
        self.buf[:] = self._background_buf

    def draw_game_menu_backdrop(self, open_pixels):
        """Freeze game *visually* when sliding settings over it.

        Reuse the preallocated background buffer, not a third 136KB
        allocation. Simulation and touch still run. Once the sheet closes,
        invalidate the landscape cache because it held a scene snapshot.
        """
        if not self._menu_backdrop_active:
            self._background_buf[:] = self.buf
            self._menu_backdrop_active = True
            self._background_stamp = None
        if open_pixels >= 272:
            self.fb.fill(0)
        else:
            self.buf[:] = self._background_buf

    def release_game_menu_backdrop(self):
        if self._menu_backdrop_active:
            self._menu_backdrop_active = False
            self._background_stamp = None
        self._menu_idle_key = None

    def game_menu_frame_needed(self, open_pixels, target, dragging,
                               now, key):
        """Throttle *unchanged* fully open menus to one refresh per second.

        Does not throttle touch polling or life simulation. Every action
        changing the visible menu key forces an immediate redraw.
        """
        if (open_pixels < 272 or target != 272 or dragging):
            self._menu_idle_key = None
            return True
        if (key != self._menu_idle_key or
                self._clock.ticks_diff(now, self._menu_idle_at) >= 1000):
            self._menu_idle_key = key
            self._menu_idle_at = now
            return True
        return False

    def _render_osd(self):
        """Actual completed frame submissions per second (not LCD scan rate).

        CPU MHz is read from machine.freq() at init; SPI MHz is the selected
        bus configuration, not a measured on-wire frequency.
        """
        now = self._clock.ticks_ms()
        self._frame_count += 1
        elapsed = self._clock.ticks_diff(now, self._frame_started)
        if elapsed >= 1000:
            self.fps_x10 = (self._frame_count * 10000 + elapsed // 2) // elapsed
            self.touch_hz = (self._touch_reads * 1000 + elapsed // 2) // elapsed
            self._touch_reads = 0
            self._frame_started = now
            self._frame_count = 0
        fb = self._osd_fb
        fb.fill(0x0000)
        if self.osd_enabled:
            fps = min(self.fps_x10, 9999)
            # Tiny ASCII debug font is deliberately separate from the Noto
            # Sans Bold game/menu typography. Black/white avoid RGB/BGR drift.
            # Keep each line under 30 monospace characters at 240px.
            fb.text("F%d.%d C%d S%d T%d" % (fps // 10, fps % 10,
                    self.cpu_mhz, SPI_HZ // 1000000, self.touch_hz),
                    2, 0, 0xFFFF)
            fb.text("L%d D%d TX%d GC%d" % (
                    self.logic_ms, self.draw_ms, self.tx_ms,
                    getattr(self, "gc_ms", 0)), 2, 9, 0xFFFF)

    def mostrar(self):
        # ILI9341 RAMWR must cover all 320 rows. Previous code wrote just the
        # 284px logical viewport, leaving ghosts in the physical top/bottom.
        self._render_osd()
        tx_start = self._clock.ticks_ms()
        self.cmd(0x2A, b"\x00\x00\x00\xef")
        self.cmd(0x2B, b"\x00\x00\x01\x3f")
        self.cs.value(0)
        try:
            self.dc.value(0)
            self.spi.write(b"\x2c")
            self.dc.value(1)
            # 18px OSD + 284px game + 18px clean bottom, in one RAMWR.
            # No change to the shared game's 240x284 framebuffer ABI.
            for chunk in self._tx_chunks:
                self.spi.write(chunk)
        finally:
            self.cs.value(1)
            self.tx_ms = self._clock.ticks_diff(self._clock.ticks_ms(), tx_start)

class Toque:
    def __init__(self, i2c, machine, clock=time):
        self.i2c = i2c
        self.clock = clock
        self._last_point = None
        self._last_seen_ms = clock.ticks_ms()
        self.mirror_x = False
        self.monitor = None
        pin = machine.Pin(18, machine.Pin.OUT, value=1)
        pin.value(0)
        sleep_ms(clock, 10)
        pin.value(1)
        sleep_ms(clock, 150)

    def ler(self):
        monitor = getattr(self, "monitor", None)
        if monitor is not None:
            monitor._touch_reads += 1
        try:
            raw = self.i2c.readfrom_mem(TOUCH, 2, 5)
        except OSError:
            raw = b""
        point = None
        if (len(raw) == 5 and (raw[0] & 15) == 1 and
                ((raw[1] >> 6) & 3) in (0, 2)):
            raw_x = ((raw[1] & 15) << 8) | raw[2]
            if getattr(self, "mirror_x", False) and 0 <= raw_x < W:
                raw_x = W - 1 - raw_x
            point = to_game(raw_x, ((raw[3] & 15) << 8) | raw[4])
        clock = getattr(self, "clock", None)
        if clock is None:
            return point  # host fixture without a clock: direct decoding
        now = clock.ticks_ms()
        if point is not None:
            self._last_point = point
            self._last_seen_ms = now
            return point
        # One dropped I2C report must not end a swipe. A genuine release
        # is acknowledged after at most TOUCH_GAP_MS, not held indefinitely.
        last = getattr(self, "_last_point", None)
        if last is not None and clock.ticks_diff(now, self._last_seen_ms) < TOUCH_GAP_MS:
            return last
        self._last_point = None
        return None

class Relogio:
    """No physical RTC: if internal time invalid, simulate clock; epoch=0."""
    def __init__(self, clock=time):
        self.clock = clock
        self.start = clock.ticks_ms()
    def valid(self):
        try:
            return 2025 <= self.clock.localtime()[0] <= 2099
        except (ValueError, OSError):
            return False
    def ler(self):
        if self.valid():
            return tuple(self.clock.localtime()[:6])
        elapsed = max(0, self.clock.ticks_diff(self.clock.ticks_ms(), self.start))//60000
        return (2026, 1, 1, (12+elapsed//60)%24, elapsed%60, 0)
    def epoch(self):
        return int(self.clock.time()) if self.valid() else 0
    def acertar(self, *_):
        return False
    def somar_minutos(self, _):
        return False

class Movimento:
    available = False
    def forca_g(self):
        return 1.0

class Bateria:
    def __init__(self, machine):
        self.adc = machine.ADC(machine.Pin(9))
        attn = getattr(machine.ADC, "ATTN_11DB", None)
        if attn is not None:
            self.adc.atten(attn)
    def voltage_v(self):
        if hasattr(self.adc, "read_uv"):
            return 2*self.adc.read_uv()/1000000.0
        return 2*3.3*self.adc.read_u16()/65535.0
    def porcentagem(self):
        return None  # voltage is NOT a reliable SoC estimate
    def carregando(self):
        return False
    def tecla(self):
        return False

class SerializedI2C:
    """Serialize shared FT6336G touch and ES8311 codec bus transactions.

    The audio thread may write ES8311 registers while the main thread reads
    FT6336G. Both must use the same lock around complete I2C operations.
    """

    def __init__(self, bus, lock):
        self._bus, self._lock = bus, lock

    def readfrom_mem(self, *args, **kwargs):
        self._lock.acquire()
        try:
            return self._bus.readfrom_mem(*args, **kwargs)
        finally:
            self._lock.release()

    def writeto_mem(self, *args, **kwargs):
        self._lock.acquire()
        try:
            return self._bus.writeto_mem(*args, **kwargs)
        finally:
            self._lock.release()

    def __getattr__(self, name):
        return getattr(self._bus, name)


class SomDesligado:
    available = False
    microphone_available = False
    @property
    def ligado(self):
        return False
    @ligado.setter
    def ligado(self, _):
        pass
    def tocar(self, _):
        return False
    def atualizar(self):
        pass
    def volume_mic(self):
        return 0
    def close(self):
        pass

class Profile:
    profile_id = PROFILE_ID
    def __init__(self, i2c, tela, toque, som, bateria, botao, clock):
        self.i2c, self.tela, self.toque = i2c, tela, toque
        self.mov, self.relogio = Movimento(), Relogio(clock)
        self.som, self.bateria, self.botao = som, bateria, botao
        self.capabilities = {"rtc_write": False, "imu": False,
                             "audio": bool(getattr(som,"available",False)),
                             "microphone": False, "power_key": False}
    def close(self):
        self.som.close()

def create_profile(*, enabled=False, audio_factory=None,
                   machine_module=None, framebuffer_module=None, clock=time):
    if enabled is not True:
        raise RuntimeError("ES3C28P requires explicit launcher")
    if machine_module is None:
        import machine as machine_module
    if framebuffer_module is None:
        import framebuf as framebuffer_module
    Pin = machine_module.Pin
    bus = machine_module.I2C(0, scl=Pin(15), sda=Pin(16), freq=400000)
    try:
        import _thread
        bus = SerializedI2C(bus, _thread.allocate_lock())
    except (ImportError, MemoryError):
        # The audio factory falls back to main-thread I2S on no _thread.
        pass
    screen = Tela(machine_module, framebuffer_module, clock)
    touch = Toque(bus, machine_module, clock)
    touch.monitor = screen
    sound = audio_factory(bus, machine_module=machine_module, clock=clock) if audio_factory else SomDesligado()
    return Profile(bus, screen, touch, sound, Bateria(machine_module),
                   Pin(0, Pin.IN, Pin.PULL_UP), clock)

def read_sd_sector(*, machine_module=None):
    """Manual SDMMC LBA0 read-only check, no mount and no writes."""
    if machine_module is None:
        import machine as machine_module
    Pin = machine_module.Pin
    card = machine_module.SDCard(slot=1, width=4, sck=Pin(38), cmd=Pin(40),
                                 data=(Pin(39), Pin(41), Pin(48), Pin(47)))
    try:
        block = bytearray(512)
        card.readblocks(0, block)
        return bytes(block)
    finally:
        card.deinit()

def status_led(rgb, *, machine_module=None, neopixel_module=None):
    """Only invoked explicitly. Does not touch WS2812 at startup."""
    if len(rgb)!=3 or any(type(n) is not int or n<0 or n>255 for n in rgb):
        raise ValueError("RGB channels must be 0..255")
    if machine_module is None:
        import machine as machine_module
    if neopixel_module is None:
        import neopixel as neopixel_module
    p = neopixel_module.NeoPixel(machine_module.Pin(42), 1)
    p[0] = tuple(rgb)
    p.write()
