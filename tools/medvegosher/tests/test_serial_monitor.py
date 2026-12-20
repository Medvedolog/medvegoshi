import threading
import unittest
from types import SimpleNamespace
from unittest.mock import Mock

from tools.medvegosher import serial_monitor


class MonitorTests(unittest.TestCase):
    def test_reconnect_read_only_and_preserve_split_utf8(self):
        stop = threading.Event()
        absent = Mock()
        absent.open.side_effect = OSError("removed")
        board = Mock(in_waiting=32)
        payload = "Пуск\r\n".encode("utf-8")
        chunks = iter((payload[:1], payload[1:]))
        events = []

        def emit(kind, value):
            events.append((kind, value))
            if kind == "text":
                stop.set()

        board.read.side_effect = lambda count: next(chunks)
        serial = SimpleNamespace(Serial=Mock(side_effect=(absent, board)),
                                 SerialException=OSError)
        serial_monitor.listen("COM5", stop, emit, serial_module=serial, retry=0)
        self.assertEqual(serial.Serial.call_count, 2)
        self.assertEqual(serial.Serial.call_args.kwargs["baudrate"], 115200)
        for port in (absent, board):
            self.assertIs(port.dtr, False)
            self.assertIs(port.rts, False)
            self.assertEqual(port.port, "COM5")
            port.write.assert_not_called()
            port.close.assert_called_once()
        self.assertTrue(any("Ожидаю COM5" in value for kind, value in events))
        self.assertEqual([v for k, v in events if k == "text"], ["Пуск\r\n"])

    def test_rejects_bad_port_without_opening(self):
        serial = SimpleNamespace(Serial=Mock(), SerialException=OSError)
        with self.assertRaises(ValueError):
            serial_monitor.listen("COM0", threading.Event(), Mock(), serial_module=serial)
        serial.Serial.assert_not_called()
