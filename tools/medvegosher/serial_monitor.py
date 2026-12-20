"""Read-only serial console; no bootloader commands or reset pulses."""
import codecs
import re


def listen(port, stop, emit, *, serial_module=None, retry=0.4):
    if not re.fullmatch(r"COM[1-9][0-9]{0,3}", port, re.I):
        raise ValueError("Некорректный COM-порт")
    if serial_module is None:
        import serial as serial_module
    last_status = ""

    def status(value):
        nonlocal last_status
        if value != last_status:
            emit("status", value)
            last_status = value

    while not stop.is_set():
        connection = None
        decoder = codecs.getincrementaldecoder("utf-8")(errors="replace")
        try:
            connection = serial_module.Serial(
                port=None, baudrate=115200, timeout=0.12,
                xonxoff=False, rtscts=False, dsrdtr=False)
            # Set inactive levels before opening; never pulse pins or write bytes.
            connection.dtr = False
            connection.rts = False
            connection.port = port
            connection.open()
            status(f"Подключено: {port} · 115200 · только чтение")
            while not stop.is_set():
                chunk = connection.read(min(max(connection.in_waiting, 1), 8192))
                if chunk:
                    text = decoder.decode(chunk)
                    if text:
                        emit("text", text)
                    stop.wait(0.02)
        except (serial_module.SerialException, OSError) as exc:
            status(f"Ожидаю {port}: {exc}")
        finally:
            if connection is not None:
                try:
                    connection.close()
                except (serial_module.SerialException, OSError):
                    pass
            tail = decoder.decode(b"", final=True)
            if tail:
                emit("text", tail)
        stop.wait(retry)
