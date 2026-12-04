"""ES3C28P text renderer: one Noto Sans Bold family everywhere.

Uses the exact pinned Noto data from V1. Compact UI labels project the 16px
font at 3/4 scale; partial-coverage edges retain subdued RGB565 antialiasing.
Speech bubbles request the native 16px body glyphs instead of compact 12px.
The port is the only one that opts into the shared drawing hooks.
"""
from ports import v1_menu_font as font

try:
    import medve_rgb565 as _native_font
except ImportError:
    _native_font = None  # Host previews and older firmware retain Python AA.

W, H = 240, 284
SMALL_H = 15


def _safe(text):
    return "".join(ch if font._index(ch) >= 0 else "?" for ch in str(text))[:32]


def _small_width(s):
    # Source glyph advances are quarters of a pixel.
    return (sum(font._BODY_WIDTHS[font._glyph(ch)] for ch in s) * 3 + 8) // 16


def _draw_small(fb, s, x, y, color):
    """Project approved Noto spans without introducing a second font."""
    advances, offsets, spans = font._BODY_WIDTHS, font._BODY_OFFSETS, font._BODY_SPANS
    xq = 0
    # Pixel reads are reserved for edge spans; solid strokes stay fast.
    # Cache both low coverage shades for a uniform background run.
    fg = font._unwire(color)
    last_bg = -1
    shade1 = shade2 = 0
    for ch in s:
        i = font._glyph(ch)
        q = i * 2
        at = offsets[q] | offsets[q + 1] << 8
        end = offsets[q + 2] | offsets[q + 3] << 8
        gx = (xq + 2) // 4 - font._X_PAD
        while at < end:
            hi, lo = spans[at], spans[at + 1]
            yy = (hi >> 3) * 3 // 4
            px0 = gx + (((hi & 1) << 4) | (lo >> 4))
            length = (lo & 15) + 1
            x0 = x + (px0 * 3 + 2) // 4
            x1 = x + ((px0 + length) * 3 + 2) // 4
            if x1 <= x0:
                x1 = x0 + 1
            alpha = (hi >> 1) & 3
            if alpha == 3:
                fb.fill_rect(x0, y + yy, x1 - x0, 1, color)
            elif alpha:
                # The former 1-bit cutoff made diagonal Cyrillic stems jagged.
                # Preserve the font's two soft edge levels without blurring
                # solid interiors or upscaling an 8x8 bitmap.
                for px in range(x0, x1):
                    bg = fb.pixel(px, y + yy)
                    if bg is not None:
                        if bg != last_bg:
                            last_bg = bg
                            shade1 = font._blend(fg, bg, 1)
                            shade2 = font._blend(fg, bg, 2)
                        fb.pixel(px, y + yy, shade1 if alpha == 1 else shade2)
            at += 2
        xq += advances[i]


class Typography:
    def __init__(self, fb, rgb565_buffer=None):
        self.fb = fb
        # The ES3C28P framebuffer already owns a bytearray. Do not copy it.
        self._native_buffer = rgb565_buffer
        self._native_glyphs = None
        self._native_views = None
        if (rgb565_buffer is not None and _native_font is not None and
                getattr(_native_font, 'FONT_ABI', 0) == 1):
            # Reuse glyph-index storage; avoid allocating a new bytes object
            # for every label on every game frame.
            self._native_glyphs = bytearray(32)
            self._native_views = tuple(
                memoryview(self._native_glyphs)[:n] for n in range(33))

    def metrics(self, text, esc=1):
        s = _safe(text)
        if esc == 2:
            return (font.measure(s, 1), font.height(1))
        return (_small_width(s), SMALL_H)

    def measure(self, text, esc=1):
        return self.metrics(text, esc)[0]

    def _fit(self, s, width, scale):
        measure = (lambda v: font.measure(v, 1)) if scale else _small_width
        if width <= 0:
            return ""
        if measure(s) <= width:
            return s
        ellipsis = "…"
        while s and measure(s + ellipsis) > width:
            s = s[:-1]
        return s + ellipsis if s else ""

    def draw(self, text, x, y, color, esc=1, box=None):
        s = _safe(text)
        if not s:
            return True
        scale = 1 if esc == 2 else 0
        if box is not None:
            bx, by, bw, bh = box
            if bh and bh < font.height(1):
                scale = 0
            elif bh >= font.height(1):
                scale = 1
            metric = (lambda v: font.measure(v, 1)) if scale else _small_width
            s = self._fit(s, int(bw) - 4, scale)
            x = bx + (bw - metric(s)) // 2
            if bh:
                y = by + (bh - (font.height(1) if scale else SMALL_H)) // 2
        else:
            width = max(0, W - max(0, int(x)) - 2)
            s = self._fit(s, width, scale)
        if s:
            if self._native_views is not None:
                # The glyph views were allocated once at screen startup.
                # Packed spans, clipping and RGB565 writes run in one C call.
                for i, ch in enumerate(s):
                    self._native_glyphs[i] = font._glyph(ch)
                _native_font.draw_text_into(
                    self._native_buffer, W, H, self._native_views[len(s)],
                    int(x), int(y), color, not scale,
                    font._BODY_WIDTHS, font._BODY_OFFSETS, font._BODY_SPANS)
            elif scale:
                font.draw(self.fb, s, int(x), int(y), color, 1)
            else:
                _draw_small(self.fb, s, int(x), int(y), color)
        return True

    def notice(self, text, bg, fg):
        s = _safe(text)
        w = min(W - 12, self.measure(s) + 20)
        x = (W - w) // 2
        self.fb.fill_rect(x, 35, w, 24, bg)
        self.draw(s, x + 7, 39, fg)
        return True
