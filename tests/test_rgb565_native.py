"""Native RGB565 font: compare compiled C against the exact Python glyph renderer.

This test needs a host C compiler, as do the existing native Pip eye tests.
No ESP32, MicroPython headers or external font files are required.
"""
import ctypes
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from ports import v1_menu_font as noto
from ports import es3c28p_typography as typo

ROOT = Path(__file__).resolve().parents[1]


class RGB565Framebuffer:
    def __init__(self, width=240, height=284):
        self.w, self.h = width, height
        self.raw = bytearray(width * height * 2)
        # Non-uniform RGB565 background proves that AA blends correctly,
        # not just against a hard-coded black or white fill.
        for yy in range(height):
            for xx in range(width):
                r = (xx * 7 + yy * 3) & 31
                g = (xx * 3 + yy * 5) & 63
                b = (xx * 2 + yy * 7) & 31
                color = (r << 11) | (g << 5) | b
                at = (yy * width + xx) * 2
                self.raw[at] = color >> 8
                self.raw[at + 1] = color & 255

    def fill_rect(self, x, y, w, h, color):
        for py in range(max(y, 0), min(y + h, self.h)):
            for px in range(max(x, 0), min(x + w, self.w)):
                self.pixel(px, py, color)

    def pixel(self, x, y, color=None):
        if not (0 <= x < self.w and 0 <= y < self.h):
            return None
        at = (y * self.w + x) * 2
        if color is None:
            return self.raw[at] | (self.raw[at + 1] << 8)
        self.raw[at] = color & 255
        self.raw[at + 1] = (color >> 8) & 255


class NativeTextTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        native = ROOT / "ports/pip_native"
        target = Path(cls.temp.name) / "rgb565_font.so"
        subprocess.run(shlex.split(os.environ.get("CC", "cc")) + [
            "-std=c11", "-O2", "-fPIC", "-shared", "-Wall", "-Wextra",
            "-Werror", str(native / "rgb565_font.c"),
            "-o", str(target),
        ], check=True, timeout=30)
        cls.lib = ctypes.CDLL(str(target))
        cls.draw = cls.lib.medve_font_draw
        cls.draw.argtypes = [
            ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int,
            ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int,
            ctypes.c_uint16, ctypes.c_bool,
            ctypes.c_void_p, ctypes.c_size_t,
            ctypes.c_void_p, ctypes.c_size_t,
            ctypes.c_void_p, ctypes.c_size_t,
        ]
        cls.draw.restype = ctypes.c_bool

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def native_draw(self, fb, message, x, y, wire_color, compact,
                    indices=None, offsets=None):
        glyphs = bytes(noto._glyph(ch) for ch in message) if indices is None else indices
        widths = noto._BODY_WIDTHS
        offsets = noto._BODY_OFFSETS if offsets is None else offsets
        spans = noto._BODY_SPANS
        raw = (ctypes.c_uint8 * len(fb.raw)).from_buffer(fb.raw)
        glyph_buf = ctypes.create_string_buffer(glyphs)
        w_buf = ctypes.create_string_buffer(widths)
        o_buf = ctypes.create_string_buffer(offsets)
        s_buf = ctypes.create_string_buffer(spans)
        return self.draw(raw, len(fb.raw), fb.w, fb.h,
                         glyph_buf, len(glyphs), x, y, wire_color, compact,
                         w_buf, len(widths), o_buf, len(offsets),
                         s_buf, len(spans))

    def test_pixel_exact_body_and_compact_native_rendering(self):
        for msg in ("Живой Ёжик!", "Привет! Я Пип!", "Гуляшки", "Забота",
                    "12:45", "Питомец"):
            for compact in (True, False):
                for x, y in ((12, 21), (210, 250), (-4, -2)):
                    with self.subTest(msg=msg, compact=compact, x=x, y=y):
                        original = RGB565Framebuffer()
                        actual = RGB565Framebuffer()
                        color = 0x20FC
                        if compact:
                            typo._draw_small(original, msg, x, y, color)
                        else:
                            noto.draw(original, msg, x, y, color, 1)
                        self.assertTrue(self.native_draw(actual, msg, x, y, color, compact))
                        self.assertEqual(bytes(actual.raw), bytes(original.raw))

    def test_rejects_bad_glyph_offsets_without_writing(self):
        fb = RGB565Framebuffer(35, 25)
        before = bytes(fb.raw)
        self.assertFalse(self.native_draw(fb, "X", 0, 0, 0x00F8, True,
                                          indices=b"\xff"))
        self.assertEqual(bytes(fb.raw), before)
        offsets = bytearray(noto._BODY_OFFSETS)
        offsets[2:4] = b"\xff\xff"
        self.assertFalse(self.native_draw(fb, " ", 0, 0, 0x00F8, False,
                                          offsets=bytes(offsets)))
        self.assertEqual(bytes(fb.raw), before)

    def test_typography_delegates_only_with_native_bytearray(self):
        calls = []
        native = SimpleNamespace(
            FONT_ABI=1, draw_text_into=lambda *args: calls.append(args))
        fb = RGB565Framebuffer()
        with patch.object(typo, "_native_font", native):
            renderer = typo.Typography(fb, fb.raw)
            renderer.draw("Привет!", 15, 20, 0x00F8, esc=2)
            self.assertEqual(len(calls), 1)
            self.assertIs(calls[0][0], fb.raw)
            self.assertEqual(calls[0][1:3], (240, 284))
            self.assertFalse(calls[0][7])
            self.assertEqual(calls[0][3],
                             bytes(noto._glyph(ch) for ch in "Привет!"))
            renderer.draw("Пип", 20, 75, 0x00F8, esc=1)
            self.assertTrue(calls[1][7])
            renderer_no_native = typo.Typography(RGB565Framebuffer())
            renderer_no_native.draw("Пип", 20, 75, 0x00F8)


if __name__ == "__main__":
    unittest.main()
