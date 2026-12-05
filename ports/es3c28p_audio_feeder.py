"""ES3C28P I2S feeder detached from display frame pacing.

The worker is the *only* caller of ES8311/I2S mutation and atualizar().
The UI merely posts the latest sound or a volume/mute command. MicroPython's
ESP32 _thread tasks share the VM GIL, but can run between drawing bytecodes.
No timers/interrupt callbacks invoke Python audio methods.

A failed _thread.start_new_thread falls back to the original direct ES3Audio.
"""
from ports.amoled_v1_audio import _PIP_SOUNDS, _TONES
from ports.es3c28p_soundbank import MELODIES, RAW_NAMES

SERVICE_PERIOD_MS = 4
STOP_WAIT_MS = 1000
VOLUME_WAIT_MS = 800


class AudioFeeder:
    """Small one-slot control mailbox; audio engine stays worker-owned."""

    microphone_available = False

    def __init__(self, backend, threads, clock, service_period_ms=SERVICE_PERIOD_MS):
        if not 1 <= service_period_ms <= 20:
            raise ValueError("invalid audio service period")
        self._backend = backend
        self._clock = clock
        self._period = service_period_ms
        self._lock = threads.allocate_lock()
        self._sound = None  # (method, name), most recent event wins like _pending
        self._inflight = False
        self._volume_ticket = None
        self._enabled = bool(backend.ligado)
        self._closing = False
        self._stopped = False
        self._error = None
        self.threaded = True
        self.max_service_gap_ms = 0
        self.service_delays_64ms = 0
        self._last_service_ms = None
        # Do not let a startup failure strand the only ES8311 instance.
        threads.start_new_thread(self._serve, ())

    @staticmethod
    def _sleep(clock, ms):
        if hasattr(clock, "sleep_ms"):
            clock.sleep_ms(ms)
        else:
            clock.sleep(ms / 1000.0)

    def _post(self, method, name):
        if not self.ligado:
            return False
        self._lock.acquire()
        try:
            if self._closing or self._stopped:
                return False
            self._sound = (method, name)
            return True
        finally:
            self._lock.release()

    def tocar(self, name):
        if not isinstance(name, str):
            return False
        if not (name in RAW_NAMES or name in MELODIES or name in _TONES or
                name == "diagnostico" or
                (len(name) == 5 and name[:4] == "fala" and name[4] in "1234")):
            return False
        return self._post("tocar", name)

    def play_pip(self, name):
        if name not in _PIP_SOUNDS or not self.native_voice_available:
            return False
        return self._post("play_pip", name)

    def volume_mic(self):
        return 0

    @property
    def available(self):
        return not self._closing and not self._stopped and self._backend.available

    @property
    def native_voice_available(self):
        return self.available and self._backend.native_voice_available

    @property
    def ligado(self):
        return self.available and self._enabled

    @ligado.setter
    def ligado(self, enabled):
        enabled = bool(enabled)
        if self._closing:
            return
        if enabled == self._enabled:
            return
        self._lock.acquire()
        try:
            self._enabled = enabled
            if not enabled:
                self._sound = None
        finally:
            self._lock.release()

    @property
    def busy(self):
        # A diagnostic must not observe a transient idle gap between taking
        # a queued sound and submitting it to the underlying driver.
        self._lock.acquire()
        try:
            pending = self._sound is not None or self._inflight
        finally:
            self._lock.release()
        return self.available and (pending or self._backend.busy)

    @property
    def last_error(self):
        return self._error or self._backend.last_error

    def atualizar(self):
        """Game/home compatibility hook. Never service I2S on the frame loop."""
        pass

    def set_volume(self, value):
        from ports.es3c28p_audio import VOLUME_REGS
        if type(value) is not int or value not in VOLUME_REGS or not self.available:
            raise ValueError("invalid volume or audio service unavailable")
        ticket = [value, False, None]
        self._lock.acquire()
        try:
            if self._volume_ticket is not None:
                raise RuntimeError("another volume operation is pending")
            self._volume_ticket = ticket
        finally:
            self._lock.release()
        # The worker alone writes ES8311 registers. UI waits for readback
        # without calling any I2S or I2C audio method concurrently.
        for _ in range(VOLUME_WAIT_MS // 5):
            if ticket[1]:
                if ticket[2] is not None:
                    raise ticket[2]
                return
            if self._stopped:
                raise RuntimeError(self.last_error or "audio feeder stopped")
            self._sleep(self._clock, 5)
        raise RuntimeError("ES8311 volume acknowledgement timeout")

    def _serve(self):
        try:
            while True:
                self._lock.acquire()
                try:
                    stop = self._closing
                    enabled = self._enabled
                    sound = self._sound
                    self._sound = None
                    self._inflight = sound is not None
                    ticket = self._volume_ticket
                    self._volume_ticket = None
                finally:
                    self._lock.release()

                if stop:
                    break
                if self._backend.ligado != enabled:
                    self._backend.ligado = enabled
                if ticket is not None:
                    try:
                        self._backend.set_volume(ticket[0])
                    except Exception as exc:
                        ticket[2] = exc
                    finally:
                        ticket[1] = True
                if sound is not None and enabled and self._backend.available:
                    method, name = sound
                    if method == "play_pip":
                        self._backend.play_pip(name)
                    else:
                        self._backend.tocar(name)
                self._inflight = False

                # Report scheduling stalls instead of claiming to detect
                # actual I2S DMA underruns (which machine.I2S does not expose).
                if hasattr(self._clock, "ticks_ms"):
                    now = self._clock.ticks_ms()
                    if self._last_service_ms is not None and self._backend.busy:
                        gap = self._clock.ticks_diff(now, self._last_service_ms)
                        if gap > self.max_service_gap_ms:
                            self.max_service_gap_ms = gap
                        if gap > 64:
                            self.service_delays_64ms += 1
                    self._last_service_ms = now
                self._backend.atualizar()
                if not self._backend.available:
                    break
                # Save VM scheduling overhead when nothing is playing.
                idle = not self._backend.busy
                self._sleep(self._clock, 16 if idle else self._period)
        except Exception as exc:
            self._error = str(exc)
            print("ES3C28P audio worker failed:", self._error)
        finally:
            try:
                self._backend.close()
            except Exception as exc:
                self._error = self._error or str(exc)
            self._stopped = True

    def close(self):
        if self._closing:
            return
        self._lock.acquire()
        try:
            self._closing = True
            self._enabled = False
            self._sound = None
        finally:
            self._lock.release()
        # There is no _thread.join() in MicroPython. Wait boundedly for
        # the worker to silence the DAC and release I2S itself.
        for _ in range(STOP_WAIT_MS // 5):
            if self._stopped:
                return
            self._sleep(self._clock, 5)
        self._error = self._error or "audio thread stop timeout"
        print("ES3C28P audio worker stop not acknowledged")

    def __getattr__(self, name):
        # Expose read-only diagnostic fields (_pa, _tx, _warmup_until) to
        # codec_status(); no caller should directly mutate the backend.
        if name in ("_pa", "_tx", "_warmup_until"):
            return getattr(self._backend, name)
        raise AttributeError(name)
