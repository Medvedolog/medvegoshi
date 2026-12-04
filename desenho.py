# desenho.py - direcao visual "1c Diorama" do Capigoshi
# Traducao de design_handoff_capigoshi_1c/capigoshi-render.js (fonte de verdade).
# So usa primitivas do framebuf: fill_rect, rect, ellipse (cheia/contorno/metade),
# poly, pixel, line e texto 8x8. Cores em RGB e convertidas para RGB565 em C().
import math, framebuf
import font_ru
from zoo import sprites as zoo_sprites
from zoo import registry as zoo_registry
from array import array
from hw import cor, W, H

GROUND, FEET = 196, 205
CHAR_SCALE = 0.74

_fb = None
_put_game_text = _measure_game_text = None
_port_typography = None
_port_pet_scale = 1.0
_speech_bounds = None  # logical framebuffer hitbox; only last visible speech


def usar_escala_porta(multiplier=1.0):
    """Game animals only, never menu thumbnails or non-ES3C28P boards."""
    global _port_pet_scale
    if not 0.5 <= multiplier <= 1.5:
        raise ValueError("pet scale outside supported range")
    _port_pet_scale = float(multiplier)



def usar_fonte_porta(typography=None):
    """Only ES3C28P installs this; legacy IPS/AMOLED keep old rendering."""
    global _port_typography
    _port_typography = typography



def usar(fb):
    global _fb
    _fb = fb


def usar_texto_jogo(put=None, metrics=None):
    """Set native text hooks for one gameplay pass; no hooks on IPS/1:1."""
    global _put_game_text, _measure_game_text
    _put_game_text, _measure_game_text = put, metrics
    if put is None or metrics is None:
        _put_game_text = _measure_game_text = None


# ------------------------------------------------------------ cores
_cache = {}


def C(c):
    v = _cache.get(c)
    if v is None:
        v = cor(c[0], c[1], c[2])
        _cache[c] = v
    return v


def ri(v):
    """Arredonda como Math.round do JS (o framebuf so aceita inteiros)."""
    return int(math.floor(v + 0.5))


def escuro(c, f=0.55):
    return (ri(c[0] * f), ri(c[1] * f), ri(c[2] * f))


def claro(c, f=0.3):
    return (ri(c[0] + (255 - c[0]) * f), ri(c[1] + (255 - c[1]) * f), ri(c[2] + (255 - c[2]) * f))


def mistura(a, b, f=0.5):
    return (ri(a[0] + (b[0] - a[0]) * f), ri(a[1] + (b[1] - a[1]) * f), ri(a[2] + (b[2] - a[2]) * f))


def OL(c):
    return escuro(c, 0.5)               # contorno 1c: a cor da forma x 0,5


INK = (40, 30, 40)
CREME = (255, 247, 232)
TEXTO = (58, 42, 16)
BRANCO = (255, 255, 255)
VERMELHO = (226, 75, 74)
AMARELO = (255, 200, 32)
TRACK = (228, 212, 190)
STAT = {'fome': (255, 138, 42), 'alegria': (226, 80, 138),
        'energia': (58, 138, 232), 'saude': (46, 176, 96)}
TRAY = (52, 42, 54)
TRAY_BTN = (86, 72, 92)
TRAY_BAR = (96, 84, 100)
MADEIRA = (130, 88, 44)
MADEIRA_CL = (190, 140, 90)
BOL_OL = (128, 104, 86)                 # contorno dos baloes
ACC = (242, 140, 90)                    # laranja do menu
MUTEDM = (176, 156, 176)                # rotulo do menu
COCO = (90, 58, 26)

MARROM = (168, 112, 70); ESCURO = (122, 79, 46); MASCARA = (186, 128, 89)
CREME_C = (230, 192, 154); ROSA = (224, 158, 134); BOCHECHA = (214, 140, 118)
ENJOADA = (160, 190, 120); OLHO = (34, 21, 11); BOCA = (110, 40, 30)
PATO = (255, 200, 40); PATO_ESC = (205, 145, 20); LARANJA = (255, 140, 30)
LARANJA_CL = (255, 170, 90); ROXO = (128, 40, 128); LILAS = (190, 165, 230)
OLHO_PATO = (60, 40, 30)
CINZA = (205, 205, 214); CINZA_ESC = (125, 125, 138); ROSA_EL = (245, 165, 185)
PRETO = (20, 16, 20)

POLVO = (150, 108, 214); POLVO_ESC = (104, 70, 168); POLVO_CL = (196, 168, 240); ROSA_N = (244, 150, 190)
CAL = (252, 212, 84); CAL_ESC = (214, 166, 44); CAL_CL = (255, 236, 160)
CAL_BOCH = (238, 92, 66); CAL_BICO = (236, 126, 70)
CAR = (214, 148, 78); CAR_ESC = (160, 98, 44); CAR_CL = (252, 224, 182); CAR_ORELHA = (136, 82, 38)
GATO = (58, 54, 70); GATO_CL = (226, 222, 234); GATO_IRIS = (200, 232, 90)
ET = (112, 200, 92); ET_ESC = (58, 138, 62); ET_CL = (190, 240, 120)
SAPO = (150, 200, 56); SAPO_ESC = (96, 146, 36); SAPO_CL = (214, 232, 140)


# ------------------------------------------------------------ primitivas
_MASK = (15, 3, 12)                     # 0 inteira, 1 metade de cima, 2 metade de baixo


# Transformacao do personagem "vivo" (esticar, espelhar, girar). Na placa a escala multiplica
# o raio e a posicao de cada primitiva, o espelho inverte o x e o giro (so na cambalhota)
# turns one assembled character around its pivot (see personagem_vivo).
# _T also maps effect and eye positions; None = ordinary drawing.
_T = None


def transformar(X, Y, kx, ky, rot=0.0, cy=0.0):
    global _T
    _T = (X, Y, kx, ky, rot, cy, math.cos(rot), math.sin(rot)) if (kx != 1 or ky != 1 or rot) else None


def sem_transformar():
    global _T
    _T = None


def _p(x, y):
    X, Y, kx, ky, rot, cy, cs, sn = _T
    a, b = X + (x - X) * kx, Y + (y - Y) * ky
    if rot:
        ax, by = a - X, b - cy
        return X + ax * cs - by * sn, cy + ax * sn + by * cs
    return a, b


def rect(x, y, w, h, c):
    if _T:
        if _T[4]:                                   # girando: gira o centro, mantem o tamanho
            cx, cy = _p(x + w / 2, y + h / 2)
            w, h = abs(w * _T[2]), abs(h * _T[3])
            x, y = cx - w / 2, cy - h / 2
        else:
            x0, y0 = _p(x, y)
            x1, y1 = _p(x + w, y + h)
            x, y, w, h = min(x0, x1), min(y0, y1), max(1, abs(x1 - x0)), max(1, abs(y1 - y0))
    if getattr(_fb, 'native_art', False):
        _fb.fill_rect(x, y, w, h, C(c))
    else:
        _fb.fill_rect(ri(x), ri(y), ri(w), ri(h), C(c))


def px(x, y, c):
    if _T:
        x, y = _p(x, y)
    _fb.pixel(ri(x), ri(y), C(c))


def hl(x, y, w, c):
    rect(x, y, w, 1, c)


def vl(x, y, h, c):
    rect(x, y, 1, h, c)


def linha(x1, y1, x2, y2, c):
    if _T:
        x1, y1 = _p(x1, y1)
        x2, y2 = _p(x2, y2)
    if getattr(_fb, 'native_art', False):
        _fb.line(x1, y1, x2, y2, C(c))
    else:
        _fb.line(ri(x1), ri(y1), ri(x2), ri(y2), C(c))


def ell(x, y, rx, ry, c, cheia=True, m=0):
    if _T:
        x, y = _p(x, y)
        rx, ry = rx * abs(_T[2]), ry * _T[3]
    if getattr(_fb, 'native_art', False):
        _fb.ellipse(x, y, max(0.5, rx), max(0.5, ry), C(c), cheia, _MASK[m])
    else:
        _fb.ellipse(ri(x), ri(y), ri(max(0.5, rx)), ri(max(0.5, ry)), C(c), cheia, _MASK[m])


def arco(x, y, rx, ry, c, m, g=2):
    for i in range(g):
        ell(x, y, rx - i, ry - i, c, False, m)


# Polygon scratch buffers are reused within the single-threaded scene renderer.
# The framebuf.poly call consumes the coordinates synchronously.
_poly_scratch = {}
_POLY_SCRATCH_MAX = 48


def poly(x, y, pts, c, scale=1.0):
    native = getattr(_fb, 'native_art', False)
    size = len(pts)
    # Large/unusual third-party geometry remains allocation-bounded.
    if size <= _POLY_SCRATCH_MAX:
        key = (bool(native), size)
        a = _poly_scratch.get(key)
        if a is None:
            a = [0] * size if native else array('h', [0] * size)
            _poly_scratch[key] = a
    else:
        a = [0] * size if native else array('h', [0] * size)
    if _T:
        for i in range(0, size, 2):
            qx, qy = _p(x + pts[i] * scale, y + pts[i + 1] * scale)
            a[i] = qx if native else ri(qx)
            a[i + 1] = qy if native else ri(qy)
    elif native:
        for i in range(0, size, 2):
            a[i] = x + pts[i] * scale
            a[i + 1] = y + pts[i + 1] * scale
    else:
        for i in range(0, size, 2):
            a[i] = ri(x + pts[i] * scale)
            a[i + 1] = ri(y + pts[i + 1] * scale)
    _fb.poly(0, 0, a, C(c), True)


def rrect(x, y, w, h, r, c):
    x, y, w, h = ri(x), ri(y), ri(w), ri(h)
    r = int(min(r, (w - 1) // 2, (h - 1) // 2))
    k = C(c)
    if r < 1:
        _fb.fill_rect(x, y, w, h, k)
        return
    _fb.fill_rect(x + r, y, w - 2 * r, h, k)
    _fb.fill_rect(x, y + r, w, h - 2 * r, k)
    for ex in (x + r, x + w - 1 - r):
        for ey in (y + r, y + h - 1 - r):
            _fb.ellipse(ex, ey, r, r, k, True)


_mono = bytearray(32 * 8)
_fbm = framebuf.FrameBuffer(_mono, 32 * 8, 8, framebuf.MONO_HLSB)


def texto(s, x, y, c, esc=1):
    """Port-specific proportional text, or legacy IPS 8x8 fallback."""
    x, y = ri(x), ri(y)
    typography = globals().get('_port_typography')
    if typography is not None:
        typography.draw(s, x, y, C(c), esc)
        return
    if not any(ord(ch) > 127 for ch in s):
        if esc == 1:
            _fb.text(s, x, y, C(c))
            return
        s = s[:32]
        _fbm.fill(0)
        _fbm.text(s, 0, 0, 1)
        k = C(c)
        for py in range(8):
            for pxx in range(len(s) * 8):
                if _fbm.pixel(pxx, py):
                    _fb.fill_rect(x + pxx * esc, y + py * esc, esc, esc, k)
        return

    # MicroPython framebuf.text() only supports Latin/ASCII. Draw Cyrillic
    # locally and let it handle basic punctuation and Latin characters.
    k = C(c)
    for i, ch in enumerate(s[:32]):
        xx = x + i * 8 * esc
        if font_ru.draw_char(_fb, ch, xx, y, k, esc):
            continue
        if ord(ch) > 127:             # Unknown glyph: a small fallback box.
            _fb.rect(xx + esc, y + esc, 6 * esc, 6 * esc, k)
        elif esc == 1:
            _fb.text(ch, xx, y, k)
        else:
            _fbm.fill(0)
            _fbm.text(ch, 0, 0, 1)
            for py in range(8):
                for px in range(8):
                    if _fbm.pixel(px, py):
                        _fb.fill_rect(xx + px * esc, y + py * esc, esc, esc, k)


def _medir_texto_jogo(s, esc=1):
    return _measure_game_text(s, esc) if _measure_game_text is not None else None


def texto_jogo(s, x, y, c, esc=1, box=None):
    """Queue only deliberate gameplay typography, never global drawing text."""
    if _put_game_text is None or not _put_game_text(s, ri(x), ri(y), C(c), esc, box):
        texto(s, x, y, c, esc)


def centro(s, y, c, esc=1):
    typography = globals().get('_port_typography')
    if typography is not None:
        texto(s, (W - typography.measure(s, esc)) / 2, y, c, esc)
    else:
        texto(s, (W - len(s) * 8 * esc) / 2, y, c, esc)


def etiqueta(s, y, esc=1, x=None):
    """Readable native HUD badge, or original shadowed bitmap text."""
    size = _medir_texto_jogo(s, esc)
    if size is not None:
        tw, th = size
        w, h = tw + 12, th + 6
        if x is None:
            x = (W - w) // 2
        rrect(x, y, w, h, 6, TRAY)
        texto_jogo(s, x + 6, y + 3, CREME, esc, (x, y, w, h))
        return w
    w = len(s) * 8 * esc + 12
    if x is None:
        x = ri((W - w) / 2)
    texto(s, x + 7, y + 5, escuro(CREME, 0.25), esc)
    texto(s, x + 6, y + 4, CREME, esc)
    return w


# ------------------------------------------------------------ fases do dia
def _fase(nome, ini, fim, ceu, grama, grama_e, lago, longe, perto, estrelas=False):
    return {'nome': nome, 'ini': ini, 'fim': fim, 'ceu': ceu, 'grama': grama, 'grama_e': grama_e,
            'lago': lago, 'longe': longe, 'perto': perto, 'estrelas': estrelas}


NASCER_SOL, POR_SOL = 6, 18      # o sol nasce as 6h e se poe as 18h; a lua faz o arco da noite

FASES = (
    _fase('Madrugada', 0, 5, ((14, 18, 52), (22, 28, 70), (34, 42, 92)), (24, 74, 52), (16, 52, 38),
          (36, 64, 120), (26, 32, 78), (22, 60, 48), True),
    _fase('Amanhecer', 5, 7, ((236, 150, 130), (250, 176, 130), (255, 214, 170)), (70, 160, 90),
          (44, 116, 66), (130, 180, 220), (196, 134, 150), (60, 140, 80)),
    _fase('Dia', 7, 17, ((92, 178, 248), (130, 200, 250), (170, 222, 252)), (46, 176, 96),
          (30, 124, 66), (90, 170, 235), (110, 180, 210), (40, 150, 84)),
    _fase('Por do sol', 17, 18.5, ((236, 110, 96), (250, 150, 90), (255, 204, 130)), (60, 150, 86),
          (36, 106, 60), (240, 160, 120), (186, 104, 120), (50, 130, 74)),
    _fase('Crepusculo', 18.5, 20, ((52, 44, 104), (90, 68, 132), (160, 104, 140)), (36, 100, 66),
          (24, 70, 48), (84, 80, 150), (72, 58, 120), (30, 84, 58), True),
    _fase('Noite', 20, 24, ((14, 18, 52), (18, 24, 62), (28, 34, 80)), (20, 70, 45), (14, 50, 34),
          (30, 60, 110), (20, 26, 68), (18, 56, 42), True),
)


def fase_de(h):
    for f in FASES:
        if f['ini'] <= h < f['fim']:
            return f
    return FASES[5]


def e_noite(h):
    return fase_de(h)['estrelas']


# ------------------------------------------------------------ cena
def nuvem(x, y, c):
    ell(x, y, 12, 6, c); ell(x - 8, y + 2, 8, 5, c); ell(x + 9, y + 2, 8, 5, c)


def capim(x, y, c, h=1):
    for dx, alt in ((-4, 8 * h), (0, 11 * h), (4, 8 * h)):
        meio = int(dx / 2)
        linha(x + meio, y, x + dx, y - alt, c)
        linha(x + meio + 1, y, x + dx + 1, y - alt, c)


def arvore(x, y, c, tam, ol=False):
    rect(x - 2, y - tam, 4, tam, MADEIRA)
    if ol:
        ell(x, y - tam - 6, tam * 0.8 + 1, tam * 0.7 + 1, OL(c))
    ell(x, y - tam - 6, tam * 0.8, tam * 0.7, c)


def ceu(ph, hora, t, wx=None):
    """wx = clima de verdade (dict de 0 a 1: nuvem, chuva, neve, raio, neblina, vento) ou None."""
    b = ph['ceu']
    cinza = 0
    if wx:
        cinza = min(0.8, wx['nuvem'] * 0.45 + wx['chuva'] * 0.3 + wx['raio'] * 0.4 + wx['neblina'] * 0.35)
        if cinza > 0.05:
            alvo = (58, 62, 84) if ph['estrelas'] else (132, 140, 154)
            b = (mistura(b[0], alvo, cinza), mistura(b[1], alvo, cinza), mistura(b[2], alvo, cinza))
    faixas = (b[0], b[1], mistura(b[1], b[2]), b[2])
    cortes = (0, 60, 110, 150, GROUND)
    for i in range(4):
        rect(0, cortes[i], W, cortes[i + 1] - cortes[i], faixas[i])
    if ph['estrelas'] and cinza < 0.4:
        for i in range(30):
            f = (t // (380 + i * 61) + i * 7) % (3 + i % 3)
            if f:
                sx, sy = (i * 53 + 11) % W, 34 + (i * 37) % 120
                px(sx, sy, BRANCO)
                if i % 4 == 0 and f > 1:
                    px(sx + 1, sy, BRANCO); px(sx, sy + 1, BRANCO)
    if cinza > 0.6:
        pass                                         # ceu fechado: nem sol nem lua
    elif NASCER_SOL <= hora < POR_SOL:
        a = (hora - NASCER_SOL) / (POR_SOL - NASCER_SOL) * math.pi
        x, y = ri(120 - 100 * math.cos(a)), ri(170 - 105 * math.sin(a))
        sol = (255, 220, 60)
        ell(x, y, 12, 12, OL(sol)); ell(x, y, 11, 11, sol)
    else:
        a = ((hora - POR_SOL) % 24) / (24 - POR_SOL + NASCER_SOL) * math.pi
        x, y = ri(120 - 100 * math.cos(a)), ri(170 - 105 * math.sin(a))
        ell(x, y, 15, 15, claro(b[0], 0.12))
        ell(x, y, 9, 9, (240, 240, 220))
        ell(x + 4, y - 3, 8, 8, b[0])
    if wx and wx['nuvem'] > 0.15:
        c = mistura(claro(b[1], 0.5), (96, 100, 116), min(0.7, wx['chuva'] * 0.4 + wx['raio'] * 0.5))
        v = 1 + wx['vento'] * 3
        for i in range(2 + ri(wx['nuvem'] * 4)):
            nuvem(ri((t / (220 + i * 37) * v + i * 97) % (W + 80)) - 40, 40 + (i * 23) % 58, c)
    elif not ph['estrelas']:
        c = claro(b[1], 0.6)
        nuvem(ri((t / 220) % (W + 80)) - 40, 46, c)
        nuvem(ri((t / 300 + 150) % (W + 80)) - 40, 72, c)
    longe, perto = ph['longe'], ph['perto']
    poly(0, GROUND, (-10, 0, 40, -52, 90, 0), longe)
    poly(70, GROUND, (0, 0, 55, -66, 110, 0), longe)
    poly(150, GROUND, (0, 0, 48, -44, 100, 0), longe)
    neve = claro(longe, 0.5)
    poly(125, GROUND - 66, (0, 0, -7, 9, 7, 9), neve)
    poly(40, GROUND - 52, (0, 0, -6, 7, 6, 7), neve)
    if wx and wx['neblina'] > 0.3:                   # neblina: faixas de nevoa na frente das montanhas
        nev = mistura(b[2], BRANCO, 0.55)
        for i in range(5):
            x = ri((t / (900 + i * 210) + i * 61) % 60) - 60
            rrect(x + (i % 2) * 40, 132 + i * 12, W + 60, 7, 3, nev)
    ell(40, GROUND + 8, 90, 24, perto)
    ell(200, GROUND + 10, 80, 20, perto)


def chao(ph, t):
    rect(0, GROUND, W, H - GROUND, ph['grama'])
    rect(0, 240, W, H - 240, ph['grama_e'])
    lago = ph['lago']
    ell(202, 214, 35, 10, OL(lago)); ell(202, 214, 34, 9, lago)
    r = (t // 500) % 3
    ell(214 + r * 3, 216, 3 + r, 1.5, claro(lago, 0.4), False)
    for x in (18, 44, 96, 150):
        capim(x, 200, ph['grama_e'])
    for x in (12, 60, 118, 176, 226):
        capim(x, 258, ph['grama'], 1.4)


def cena(ph, hora, t):
    ceu(ph, hora, t)
    chao(ph, t)


def tempo(wx, t, ate=224):
    """Chuva, neve, vento, neblina e raio por cima da cena (ate a linha `ate`)."""
    n = int(wx['chuva'] * 44)
    if n:
        inc = 0.12 + wx['vento'] * 0.5
        for i in range(n):
            y = (i * 71 + t * (0.26 + (i % 5) * 0.03)) % ate
            x = (i * 37 + y * inc) % W
            linha(x, y, x + inc * 5, min(ate - 1, y + 5), (206, 224, 246))
    n = int(wx['neve'] * 40)
    for i in range(n):
        y = (i * 67 + t * 0.03 * (1 + (i % 3) * 0.3)) % ate
        x = (i * 41 + math.sin(t / 900 + i) * 6 + t * wx['vento'] * 0.03) % W
        rect(x, y, 2, 2, BRANCO)
    for i in range(int(wx['vento'] * 8)):
        x = (i * 83 + t * 0.25) % (W + 40) - 20
        hl(x, 44 + (i * 47) % 150, 8 + (i % 3) * 4, CREME)
    if wx['raio'] > 0.3:
        f = t % 9000
        if f < 110 or 200 < f < 270:
            x, y = 40 + (t // 9000 * 67) % 150, 18
            for dx, dy in ((-8, 26), (6, 22), (-10, 30), (4, 26)):
                linha(x, y, x + dx, y + dy, (255, 250, 200)); linha(x + 1, y, x + dx + 1, y + dy, (255, 250, 200))
                x, y = x + dx, y + dy


def presente(tipo, x, y, t):
    """Presente de um amigo no gramado; y = chao. Tipos: caixa, flor, coracao, estrela, bola, capim."""
    ell(x, y + 1, 7, 2, (30, 110, 60))
    if tipo == 'flor':
        vl(x, y - 9, 9, (40, 140, 70))
        for dx, dy in ((-3, 0), (3, 0), (0, -3), (0, 3)):
            ell(x + dx, y - 10 + dy, 2.5, 2.5, (244, 130, 170))
        ell(x, y - 10, 1.8, 1.8, AMARELO)
    elif tipo == 'coracao':
        coracao(x, y - 9 - (t // 400) % 2)
    elif tipo == 'estrela':
        poly(x, y - 7, (0, -7, 2, -2, 7, 0, 2, 2, 0, 7, -2, 2, -7, 0, -2, -2), OL(AMARELO))
        poly(x, y - 7, (0, -6, 1.5, -1.5, 6, 0, 1.5, 1.5, 0, 6, -1.5, 1.5, -6, 0, -1.5, -1.5), AMARELO)
    elif tipo == 'bola':
        icone_botao(1, x, y - 7)
    elif tipo == 'capim':
        capim(x, y, (20, 100, 50), 1.1); capim(x + 4, y, (30, 124, 66), 0.8)
    else:
        rect(x - 7, y - 11, 14, 11, OL(VERMELHO)); rect(x - 6, y - 10, 12, 9, VERMELHO)
        rect(x - 1, y - 10, 2, 9, AMARELO); rect(x - 6, y - 7, 12, 2, AMARELO)
        ell(x - 3, y - 13, 3, 2, AMARELO); ell(x + 3, y - 13, 3, 2, AMARELO)


def tela_wifi(qr, linhas, celular=False):
    """Tela de configurar o Wi-Fi: QR de entrar na rede da placa e o passo a passo."""
    rect(0, 0, W, H, TRAY)
    centro('Wi-Fi питомца', 14, CREME)
    n = len(qr)
    k = 144 // n
    lado = n * k
    x0, y0 = (W - lado) // 2, 36
    rrect(x0 - 10, y0 - 10, lado + 20, lado + 20, 8, BRANCO)
    for j in range(n):
        v = qr[j]
        for i in range(n):
            if v >> (n - 1 - i) & 1:
                _fb.fill_rect(x0 + i * k, y0 + j * k, k, k, 0)
    if celular:
        rrect(x0 + lado // 2 - 22, y0 + lado // 2 - 12, 44, 24, 6, ACC)
        centro('OK!', y0 + lado // 2 - 4, INK)
    y = y0 + lado + 18
    for i, s in enumerate(linhas):
        stride = 18 if _port_typography is not None else 12
        centro(s, y + i * stride, ACC if s.startswith('>') else CREME)


# ------------------------------------------------------------ personagens
def termometro(tx, ty):
    rect(tx, ty, 3, 12, BRANCO)
    ell(tx + 1, ty + 12, 3, 3, VERMELHO)
    rect(tx + 1, ty + 5, 1, 7, VERMELHO)


def _rel(cx, pe, s, ol, anel):
    def E(dx, dy, rx, ry, c, fora=False):
        x, y = cx + dx * s, pe + dy * s
        RX, RY = max(1, rx * s), max(1, ry * s)
        oc = ol(c) if ol else (anel(c) if fora and anel else None)
        if oc and fora:
            ell(x, y, RX + 1, RY + 1, oc)
        ell(x, y, RX, RY, c)

    def P(dx, dy, pts, c):
        # Scale coordinates in the reusable polygon buffer, not via a list
        # allocation for every ear, mouth and body detail on every frame.
        poly(cx + dx * s, pe + dy * s, pts, c, s)

    def R(dx, dy, w, h, c):
        rect(cx + dx * s, pe + dy * s, w * s, max(1, h * s), c)

    def A(dx, dy, rx, ry, c, m, g=2):
        arco(cx + dx * s, pe + dy * s, rx * s, ry * s, c, m, g)
    return E, P, R, A


def capi(cx, pe, olhos, boca, doente, s, ol):
    # Low round ears and a broad, blunt snout are Capi's silhouette cues.
    E, P, R, A = _rel(cx, pe, s, ol, None)
    fur, shade, muzzle = (180, 122, 73), (126, 81, 48), (213, 161, 109)
    light, ear, pad = (238, 198, 144), (211, 145, 112), (58, 45, 40)
    E(0, -34, 34, 28, fur, 1)
    E(0, -28, 23, 18, light)
    E(-19, -4, 11, 5, shade, 1); E(19, -4, 11, 5, shade, 1)
    E(-22, -37, 8, 9, fur, 1); E(22, -37, 8, 9, fur, 1)
    E(-21, -98, 7, 6, shade, 1); E(21, -98, 7, 6, shade, 1)
    E(-21, -98, 4, 3, ear); E(21, -98, 4, 3, ear)
    E(0, -77, 29, 25, fur, 1)
    P(0, -63, (-23, -8, 23, -8, 26, -3, 25, 9, 19, 14, -19, 14,
                -25, 9, -26, -3), shade)
    P(0, -64, (-21, -7, 21, -7, 24, -2, 23, 8, 18, 11, -18, 11,
                -23, 8, -24, -2), muzzle)
    E(0, -59, 16, 5, light)
    bc = ENJOADA if doente else BOCHECHA
    E(-18, -68, 4, 2.3, bc); E(18, -68, 4, 2.3, bc)
    eyes = ((-12, -78, 6), (12, -78, 6))
    _olhos(E, R, A, eyes, olhos, OLHO, fur)
    P(0, -66, (-6, 0, 6, 0, 4, 3, -4, 3), OLHO)
    _boca(E, A, boca, 0, -59, 1.05, OLHO)
    if boca == 'sorriso':
        R(-2.5, -56, 2, 2.5, BRANCO); R(.5, -56, 2, 2.5, BRANCO)
    # Gold headphone cups and raised band remain legible at carousel scale.
    A(0, -79, 31, 26, pad, 1, 2)
    for x in (-30, 30):
        E(x, -80, 6, 9, pad)
        E(x, -80, 3, 6, AMARELO)
        R(x - 1, -84, 2, 2.5, light)
    if doente:
        termometro(cx + 33 * s, pe - 59 * s)
    return pe - 77 * s, pe - 105 * s, 36 * s, [
        (cx + ox * s, pe + oy * s) for ox, oy, _ in eyes]


def pato(cx, pe, olhos, boca, doente, s, ol):
    """Совёнка, using the original stable pato save and peer ID."""
    E, P, R, A = _rel(cx, pe, s, ol, None)
    ink, rim = (55, 36, 45), (113, 70, 58)
    shade, brown, caramel = (138, 84, 65), (174, 110, 73), (200, 140, 92)
    honey, buff, cream = (226, 165, 108), (246, 202, 141), (255, 223, 171)
    plum_dark, plum, berry = (91, 40, 71), (143, 66, 105), (182, 88, 127)
    berry_light, pom_light = (219, 124, 153), (244, 167, 180)
    amber, gold = (174, 106, 49), (236, 177, 82)

    # Oval fluffy body and layered wings with clearly separated feather tips.
    E(0, -31, 28, 31, brown, 1)
    E(0, -30, 26, 28.5, shade)
    E(-1.8, -34, 24, 25.3, brown)
    E(-2, -27, 19.5, 21.5, honey)
    E(-3.6, -28.3, 17.0, 19.1, buff)
    for y, xs in ((-38,(-6,6)),(-30,(-10,0,10)),(-21,(-6,6))):
        for x in xs:
            A(x,y,2.6,1.9,caramel,2,2)
    for side in (-1, 1):
        x = side * 22
        P(x,-28,(-7*side,-15,1*side,-19,8*side,-12,10*side,-2,8*side,9,
                  4*side,14,1*side,11,-1*side,13,-4*side,7,-7*side,2), rim)
        E(x - 1.4 * side,-31,7.2,13.5,caramel if side<0 else brown)
        E(x - 3.2 * side,-34,3.6,8.6,honey if side<0 else caramel)
        for dx, dy in ((4,3),(0,5)):
            A(x + side*dx,-26+dy,2.3,3.0,shade,2,2)
        E(12*side,-3.2,9.0,5.0,amber,1)
        E(12*side-.6,-4.1,7.2,3.1,gold)
        R(12*side-2.4,-3.0,1.15,2.0,amber)
        R(12*side+1.55,-3.0,1.15,2.0,amber)

    # Two light facial discs make the front silhouette unmistakably owlish.
    E(0,-74,32,26.5,brown,1)
    E(0,-73,30.5,24.7,shade)
    E(-1.2,-76,29.5,23.3,caramel)
    E(-4.0,-82,25.5,16.5,honey)
    E(0,-66.8,24.25,15.4,buff)
    for ox in (-13.4,13.4):
        E(ox,-74,16.3,17.25,amber)
        E(ox-.35,-75,15.1,16.3,buff)
        E(ox-.6,-75.7,13.8,14.4,cream)
        bc = ENJOADA if doente else (224,136,115)
        E(ox*1.49,-65.2,5.1,2.7,bc)
    eyes = ((-13.0,-76.4),(13.0,-76.4))
    for x,y in eyes:
        if olhos == 'fechados' or boca == 'dormindo':
            A(x,y+.85,7.25,4.0,ink,2,2)
        elif olhos == 'feliz':
            A(x,y+2.9,7.35,5.75,ink,1,3)
        else:
            startled = olhos == 'susto'
            E(x,y,9.15,9.8 if startled else 8.75,ink)
            E(x,y+.7,7.6,7.9 if startled else 7.25,amber)
            E(x,y+1.65,6.35,5.65,gold)
            E(x+.3,y-.35,3.8 if startled else 4.6,5.75,ink)
            if olhos == 'sono':
                R(x-9,y-9,18,8.45,buff)
            else:
                R(x-2.25,y-3.05,2.0,2.0,(255,229,182))
                R(x+1.95,y+.5,1.05,1.05,(255,215,157))
    # The short hook is a beak, not the broad duck bill.
    P(0,-70,(-6,-2,-4,-5,4,-5,6,-2,3,4,0,6,-3,4),rim)
    P(0,-70,(-4.55,-2,-2.7,-3.95,2.6,-3.95,4.6,-2,2,3.2,0,4.4,-2,3.2),gold)
    R(-1.75,-73.1,3,1.2,cream)
    # The beak is her only mouth. The eyes carry the expressions.
    # The little beret tips to one side around its brim, including the pom-pom.
    HE, HP, _, _ = _rel(cx - 3.5*s, pe - 24*s, 0.74*s, ol, None)

    def tilt(x, y):
        y += 96
        return 0.982*x - 0.187*y, 0.187*x + 0.982*y - 96

    def hat_poly(x, y, coords, color):
        points = []
        for i in range(0, len(coords), 2):
            points.extend(tilt(x + coords[i], y + coords[i+1]))
        HP(0, 0, points, color)

    def hat_oval(x, y, rx, ry, color):
        unit = ((1,0),(.924,.383),(.707,.707),(.383,.924),(0,1),
                (-.383,.924),(-.707,.707),(-.924,.383),(-1,0),
                (-.924,-.383),(-.707,-.707),(-.383,-.924),(0,-1),
                (.383,-.924),(.707,-.707),(.924,-.383))
        points = []
        for a, b in unit:
            points.extend(tilt(x + a*rx, y + b*ry))
        HP(0, 0, points, color)

    hat_poly(0,-99,(-29,1,-27,-6,-20,-12,-11,-15,3,-16,16,-13,
                     26,-9,32,-3,32,3,26,7,10,8,-10,7,-23,7),plum_dark)
    hat_oval(-0.5,-101.5,29.0,10.0,plum)
    hat_oval(-4.7,-104.45,23.75,7.05,berry)
    hat_oval(-10.1,-106.7,15.0,3.3,berry_light)
    hat_poly(0,-95.2,(-25,-2,-15,0,3,1,25,-1,25,2,18,5,2,6,-15,5,-23,3),plum_dark)
    hat_poly(-17.5,-94.8,(0,0,35,0,35,1.6,0,1.6),berry)
    for x,y,rx,ry,col in ((-7.5,-117.0,7.85,7.4,plum_dark),
                         (-7.7,-117.9,6.45,6.15,berry),
                         (-9.3,-119.25,4.15,3.65,berry_light),
                         (-10.4,-120.15,1.75,1.65,pom_light)):
        tx,ty = tilt(x,y)
        HE(tx,ty,rx,ry,col)
    if doente:
        termometro(cx+32*s, pe-56*s)
    return pe-74*s, pe-119*s, 35*s, [(cx+ox*s, pe+oy*s) for ox,oy in eyes]


def elefante(cx, pe, olhos, boca, doente, s, ol):
    E, P, R, A = _rel(cx, pe, s, ol, lambda c: CINZA_ESC if c == CINZA else None)
    for sg in (-1, 1):
        E(sg * 32, -80, 15, 17, CINZA, 1); E(sg * 33, -80, 9, 11, ROSA_EL)
    E(0, -38, 34, 42, CINZA, 1)
    E(-14, -2, 10, 4, CINZA_ESC, 1); E(14, -2, 10, 4, CINZA_ESC, 1)
    E(0, -72, 30, 28, CINZA, 1)
    bc = ENJOADA if doente else ROSA_EL
    E(-23, -60, 5, 3, bc); E(23, -60, 5, 3, bc)
    for ox in (-12, 12):
        oy = -74
        if olhos == 'fechados':
            R(ox - 8, oy, 16, 2, PRETO)
        elif olhos == 'feliz':
            A(ox, oy + 4, 8, 7, PRETO, 1)
        elif olhos == 'susto':
            E(ox, oy, 10, 10, BRANCO, 1); E(ox, oy, 3, 3, PRETO)
        elif olhos == 'sono':
            E(ox, oy, 10, 10, BRANCO, 1); E(ox + 1, oy + 1, 5, 5, PRETO); R(ox - 11, oy - 11, 22, 11, CINZA)
        else:
            E(ox, oy, 10, 10, BRANCO, 1); E(ox + 1, oy + 1, 5, 5, PRETO); E(ox - 2, oy - 3, 2, 2, BRANCO)
    mx, my = -13, -52
    if boca == 'sorriso':
        A(mx, my, 5, 3, PRETO, 2)
    elif boca == 'triste':
        A(mx, my + 3, 5, 3, PRETO, 1)
    elif boca == 'aberta':
        E(mx, my + 1, 4, 5, BOCA)
    elif boca == 'meia':
        E(mx, my + 1, 4, 2, BOCA)
    elif boca == 'o':
        E(mx, my + 1, 3, 3, BOCA)
    # Draw the trunk rim as a single overlapping silhouette FIRST.
    # Previously every piece had its own dark rim, so the joins looked like
    # cracks and the tip looked detached on the small menu portrait.
    raised = boca == 'aberta' or olhos in ('feliz', 'alegre', 'susto')
    if raised:
        segs = ((0, -60, 9, 10), (2, -49, 8, 10), (6, -39, 8, 8),
                (15, -35, 8, 7), (23, -39, 7, 8), (25, -46, 6, 7))
        tip = (25, -49)
    else:
        segs = ((0, -60, 9, 10), (1, -49, 8, 10), (3, -38, 8, 9),
                (9, -30, 8, 7), (18, -28, 7, 6), (23, -32, 6, 6))
        tip = (24, -35)
    trunk = (170, 180, 205)
    rim = (79, 82, 112)
    for dx, dy, rx, ry in segs:
        E(dx, dy, rx + 1.6, ry + 1.6, rim)
    for dx, dy, rx, ry in segs:
        E(dx, dy, rx, ry, trunk)
    E(0, -57, 4, 7, (203, 210, 228))  # soft highlight, not a line across the trunk
    E(tip[0], tip[1], 2.6, 1.8, rim)
    if doente:
        termometro(cx + 30 * s, pe - 62 * s)
    return pe - 72 * s, pe - 102 * s, 34 * s, ((cx - 12 * s, pe - 74 * s), (cx + 12 * s, pe - 74 * s))


# --- olhos, bocas e bicos genericos dos personagens novos
def _olhos(E, R, A, pts, olhos, ink, palpebra, gato_iris=None):
    """Desenha e devolve os pontos dos olhos relativos (para as sobrancelhas do idoso)."""
    for ox, oy, k in pts:
        if olhos == 'fechados':
            R(ox - k, oy, 2 * k, 2.4, ink)
        elif olhos == 'feliz':
            A(ox, oy + k * 0.5, k * 0.85, k * 0.75, ink, 1, 2)
        elif olhos == 'susto':
            E(ox, oy, k * 1.15 + 1, k * 1.2 + 1, PRETO)
            E(ox, oy, k * 1.15, k * 1.2, BRANCO)
            E(ox, oy, k * 0.4, k * 0.45, PRETO)
        else:
            if gato_iris:
                E(ox, oy, k * 0.85, k, gato_iris)
                R(ox - 0.9, oy - k * 0.7, 1.8, k * 1.4, PRETO)
                E(ox + k * 0.3, oy - k * 0.42, k * 0.24, k * 0.24, BRANCO)
            else:
                E(ox, oy, k * 0.8, k, PRETO)
                E(ox + k * 0.28, oy - k * 0.4, k * 0.32, k * 0.32, BRANCO)
            if olhos == 'sono':
                R(ox - k - 1.5, oy - k - 1.5, 2 * k + 3, k + 1.5, palpebra)


def _boca(E, A, boca, mx, my, k, ink, w=False):
    if boca == 'sorriso':
        if w:
            A(mx - 2.6 * k, my, 2.6 * k, 2.2 * k, ink, 2, 2)
            A(mx + 2.6 * k, my, 2.6 * k, 2.2 * k, ink, 2, 2)
        else:
            A(mx, my, 4 * k, 3 * k, ink, 2, 2)
    elif boca == 'triste':
        A(mx, my + 3 * k, 4 * k, 3 * k, ink, 1, 2)
    elif boca == 'aberta':
        E(mx, my + 2 * k, 3.6 * k, 4.2 * k, BOCA)
    elif boca == 'meia':
        E(mx, my + 1 * k, 3.6 * k, 1.8 * k, BOCA)
    elif boca == 'o':
        E(mx, my + 1.2 * k, 2.3 * k, 2.7 * k, BOCA)
    else:
        E(mx, my, 1.4 * k, 1.4 * k, ink)


def _bico(E, P, A, boca, by, k, col, ink):
    b = (-6 * k, -2 * k, 6 * k, -2 * k, 0, 6 * k)
    if boca == 'aberta':
        P(0, by, (-6 * k, -2 * k, 6 * k, -2 * k, 0, 10 * k), BOCA)
        P(0, by, (-6 * k, -2 * k, 6 * k, -2 * k, 0, 2.5 * k), col)
    elif boca == 'meia':
        P(0, by, (-6 * k, -2 * k, 6 * k, -2 * k, 0, 8 * k), BOCA)
        P(0, by, (-6 * k, -2 * k, 6 * k, -2 * k, 0, 4 * k), col)
    elif boca == 'o':
        P(0, by, b, col); E(0, by + 8 * k, 2.5 * k, 2.5 * k, BOCA)
    elif boca == 'triste':
        P(0, by, b, col); A(0, by + 12 * k, 5 * k, 3 * k, ink, 1, 2)
    elif boca == 'dormindo':
        P(0, by, (-4.5 * k, -1.5 * k, 4.5 * k, -1.5 * k, 0, 4 * k), col)
    else:
        P(0, by, b, col); A(0, by + 6.5 * k, 6 * k, 3.5 * k, ink, 2, 2)


def polvo(cx, pe, olhos, boca, doente, s, ol):
    E, P, R, A = _rel(cx, pe, s, ol, lambda c: POLVO_ESC if c == POLVO else None)
    for dx, dy, rx, ry in ((-27, -13, 11, 12), (27, -13, 11, 12), (-14, -9, 10, 10), (14, -9, 10, 10), (0, -8, 10, 10)):
        E(dx, dy, rx, ry, POLVO, 1)
    for dx in (-27, -14, 0, 14, 27):
        E(dx, -4, 4, 2.5, POLVO_CL)
    E(0, -56, 38, 40, POLVO, 1); E(-18, -80, 9, 5, POLVO_CL)
    bc = ENJOADA if doente else ROSA_N
    E(-25, -45, 6, 3.5, bc); E(25, -45, 6, 3.5, bc)
    _olhos(E, R, A, ((-13, -58, 8), (13, -58, 8)), olhos, PRETO, POLVO)
    _boca(E, A, boca, 0, -44, 1, PRETO)
    if doente:
        termometro(cx + 32 * s, pe - 58 * s)
    return pe - 56 * s, pe - 96 * s, 38 * s, [(cx + ox * s, pe + oy * s) for ox, oy, _ in ((-13, -58, 8), (13, -58, 8))]


def calopsita(cx, pe, olhos, boca, doente, s, ol):
    E, P, R, A = _rel(cx, pe, s, ol, lambda c: CAL_ESC if c == CAL else None)
    if ol:
        P(0, 0, (8, -34, 38, -2, 26, 3), ol(CAL_ESC))
    P(0, 0, (10, -36, 36, -4, 24, 1), CAL_ESC)                        # cauda
    E(-9, -2, 7, 3, CAL_BICO, 1); E(9, -2, 7, 3, CAL_BICO, 1)
    E(0, -38, 27, 37, CAL, 1); E(0, -28, 17, 22, CAL_CL)
    E(-22, -38, 7, 17, CAL_ESC); E(22, -38, 7, 17, CAL_ESC)
    if ol:
        P(-2, -94, (-6, 6, 6, 6, 3, -22), ol(CAL)); P(5, -92, (-4, 5, 5, 5, 13, -15), ol(CAL))
    P(-2, -94, (-5, 6, 5, 6, 3, -20), CAL); P(5, -92, (-3, 5, 4, 5, 12, -14), CAL_ESC)   # topete
    E(0, -77, 22, 21, CAL, 1)
    bc = ENJOADA if doente else CAL_BOCH
    E(-14, -70, 6.5, 6.5, bc); E(14, -70, 6.5, 6.5, bc)
    _olhos(E, R, A, ((-9, -81, 5), (9, -81, 5)), olhos, PRETO, CAL)
    _bico(E, P, A, boca, -73, 0.8, CAL_BICO, PRETO)
    if doente:
        termometro(cx + 26 * s, pe - 60 * s)
    return pe - 77 * s, pe - 114 * s, 28 * s, [(cx + ox * s, pe + oy * s) for ox, oy, _ in ((-9, -81, 5), (9, -81, 5))]


# Small linked poses: (tail tip x, tail tip y, ear bounce, front paw lift).
# Each pose is drawn from the same anchors, including during a whole-body roll.
_DOG_POSES = (
    (42, -51, 0, 0), (46, -43, 1, 0), (46, -34, 2, 0),
    (43, -40, 1, 0), (39, -49, 0, 0),
)
_DOG_WALK = (0, 3, 5, 3, 0, -3, -5, -3)


def _dog_pose(motion, olhos, boca, doente):
    action, now = motion if motion else ('still', 0)
    facing = -1 if action == 'walk-left' else 1
    if action == 'asleep' or boca == 'dormindo':
        return 34, -12, 0, 0, 3, facing, False
    if doente or action == 'hungry':
        return 38, -22, 0, 0, 2, facing, False
    fast = action in ('greeting', 'happy', 'jump')
    frame = (now // (72 if fast else 155)) % len(_DOG_POSES)
    tx, ty, ear, paw = _DOG_POSES[frame]
    if action in ('walk-left', 'walk-right'):
        paw = _DOG_WALK[(now // 83) % len(_DOG_WALK)]
        ear = abs(paw) * 0.58
    elif action == 'jump':
        ear = -1 - frame * 0.7
        paw = 2
    elif fast:
        paw = 2 if frame in (1, 2) else 0
    chew = action == 'eating'
    nod = (2 if (now // 150) % 2 else 0) if chew else (1 if action == 'thinking' else 0)
    tongue = chew and (now // 150) % 2 == 0
    tongue = tongue or (fast and boca == 'sorriso' and frame in (1, 2, 3))
    return tx, ty, ear, paw, nod, facing, tongue


_DOG_TAILS = {}


def _dog_tail(tx, ty, facing):
    key = (tx, ty, facing)
    cached = _DOG_TAILS.get(key)
    if cached:
        return cached
    # One cubic curve starting inside the haunch, curling up as it wags.
    # The sleepy tail lies down instead. Width tapers all the way to the tip.
    x0, y0 = 18, -21
    x1, y1 = 27, -23 if ty < -24 else -16
    x2, y2 = tx - 3, ty + (12 if ty < -24 else 2)
    x3, y3 = tx + 1, ty - 3
    centres = []
    for i in range(8):
        t = i / 7
        u = 1 - t
        x = u*u*u*x0 + 3*u*u*t*x1 + 3*u*t*t*x2 + t*t*t*x3
        y = u*u*u*y0 + 3*u*u*t*y1 + 3*u*t*t*y2 + t*t*t*y3
        dx = u*u*(x1-x0) + 2*u*t*(x2-x1) + t*t*(x3-x2)
        dy = u*u*(y1-y0) + 2*u*t*(y2-y1) + t*t*(y3-y2)
        ds = math.sqrt(dx*dx + dy*dy) or 1
        centres.append((x, y, -dy/ds, dx/ds))
    outer_widths = (5.4, 5.0, 4.7, 4.4, 3.8, 3.1, 2.3, 0.8)
    inner_widths = (3.3, 3.0, 2.8, 2.7, 2.3, 1.8, 1.0)

    def band(widths):
        above, below = [], []
        for (x, y, nx, ny), r in zip(centres, widths):
            above.append((facing * (x + nx*r), y + ny*r))
            below.append((facing * (x - nx*r), y - ny*r))
        return tuple(v for point in above + below[::-1] for v in point)

    cached = (band(outer_widths), band(inner_widths))
    _DOG_TAILS[key] = cached
    return cached


def cachorro(cx, pe, olhos, boca, doente, s, ol, motion=None):
    """Карамелька: puppy silhouette and caramel toy-style shading."""
    tx, ty, ears, paw, nod, facing, tongue = _dog_pose(motion, olhos, boca, doente)
    E, P, R, A = _rel(cx, pe, s, ol, None)
    ink, rim = (62, 35, 29), (100, 50, 34)
    shade, mid, fur = (135, 72, 45), (177, 98, 52), (213, 135, 72)
    glow, gold = (236, 162, 86), (251, 194, 120)
    milk, cream = (239, 184, 125), (255, 222, 168)
    ear_brown, ear_glint = (140, 70, 42), (197, 114, 68)
    red, scarf, scarflight = (140, 44, 44), (207, 70, 65), (252, 121, 98)

    # Outline and fur follow the same curved centreline. A tapered end
    # without a pale cap reads as a tail, not a second paw.
    outer, inner = _dog_tail(tx, ty, facing)
    P(0, 0, outer, rim)
    P(0, 0, inner, mid)

    # Low hindquarters and two front feet give it a sitting puppy posture.
    E(-18, -17, 13.5, 15.5, rim, 1); E(18, -17, 13.5, 15.5, rim, 1)
    E(-20, -18, 10, 10.5, mid); E(20, -17, 10, 10.5, shade)
    E(0, -29, 24, 27, rim, 1)
    E(0, -29, 22, 25, shade); E(-2, -32, 19, 21.5, fur)
    E(-1, -25, 13.2, 17.5, milk); E(-3.5, -28, 9.5, 14, cream)
    for sign in (-1, 1):
        x = sign * 11.5
        lift = max(0, sign * paw)
        E(x, -16 - lift, 8.8, 17.2, rim)
        E(x - 0.8, -16.3 - lift, 6.8, 15.3, fur if sign < 0 else mid)
        E(x, -3.5 - lift, 10.1, 6.5, rim)
        E(x - 0.6, -4.5 - lift, 8.6, 5.1, milk)
        E(x - 1.3, -5.2 - lift, 6.5, 3.1, cream)

    # A red bandana separates head/body and gives this dog its own identity.
    P(0, -45, (-21, -7, 19, -6, 21, 4, 6, 8, -6, 20, -15, 8, -21, 3), red)
    P(0, -45, (-18, -5, 17, -4, 19, 3, 5, 6, -6, 17, -13, 7, -19, 1), scarf)
    P(0, -42, (-13, 0, 0, 3, -5, 12), scarflight)

    # The entire face follows the same small nod. Ear folds alone sway,
    # and their roots remain inside the skull, even on a jump.
    head = pe + nod * s
    E, P, R, A = _rel(cx, head, s, ol, None)
    for sign in (-1, 1):
        drop = ears * (0.88 if sign < 0 else 1.12)
        dx = sign * (32 + 0.7 * ears)
        P(0, -75, (sign * 20, -19, sign * 30, -20, dx + sign * 6, -11,
                    dx + sign * 7, 11 + drop, dx, 21 + drop,
                    sign * 25, 17 + drop, sign * 21, -4), rim)
        E(dx, -66 + drop, 8.5, 15.5, rim)
        E(dx - sign * 0.4, -67 + drop, 6.6, 13.5, ear_brown)
        E(dx - 1.5, -71 + drop, 4.1, 9.3, ear_glint)
        if sign < 0:
            E(dx - 0.8, -77 + drop, 4.5, 6, mid)
    E(0, -76, 29.4, 25.5, rim, 1)
    E(0, -76, 27.5, 24, shade)
    E(-1.4, -78, 26, 22, fur)
    E(-4.5, -82, 22, 17.1, glow)
    E(-10.5, -89.4, 11.7, 7, gold)
    E(12, -82, 13.5, 11.8, fur)
    look = -2.5 if facing < 0 else (2 if motion and motion[0] == 'walk-right' else 0)
    # Two cheeks under the nose form a distinct, forward-projecting muzzle.
    E(look, -61, 19, 11.5, mid)
    E(look - 6.5, -63, 12, 9.7, milk); E(look + 6.5, -63, 12, 9.5, milk)
    E(look - 6.9, -65, 10.8, 7.5, cream); E(look + 5.7, -65, 10.7, 7.5, cream)
    bc = ENJOADA if doente else (228, 126, 101)
    E(-23, -68, 4.4, 2.6, bc); E(23, -68, 4.4, 2.6, bc)

    eyes = ((look - 12.5, -80.4, 7.6), (look + 12.5, -80.4, 7.6))
    iris_rim, ice, pupil = (57, 112, 150), (115, 188, 215), (26, 29, 36)
    catchlight = (207, 232, 241)
    for ex, ey, rad in eyes:
        if olhos == 'feliz':
            A(ex, ey + 3.1, 6.6, 5.6, ink, 1, 3)
        elif olhos == 'fechados':
            A(ex, ey - 0.3, 6.0, 2.8, ink, 2, 2)
        else:
            wide = olhos == 'susto'
            ry = rad + (0.5 if wide else -0.2)
            E(ex, ey, 7.35, ry, ink)
            E(ex, ey + 0.2, 5.8, ry - 1.4, iris_rim)
            E(ex, ey + 1.35, 5.25, ry - 2.65, ice)
            gx = ex + (0.65 * facing if look else 0)
            gy = ey - 0.55
            E(gx, gy, 2.7 if wide else 3.65, 3.85 if wide else 4.85, pupil)
            if olhos == 'sono':
                R(ex - 7.5, ey - ry - 0.5, 15, ry - 0.15, glow)
            else:
                # At most a single logical pixel per eye. It must not read
                # as a sclera or compete with the visible blue iris.
                px(cx + (gx - 1.15) * s, head + (gy - 1.55) * s, catchlight)
    P(look, -66, (-7.5, -2.3, -5, -4.4, 4.9, -4.4, 7.1, -2.2,
                   6, 1.1, 2.5, 3.8, -2, 3.8, -6.2, 1.5), ink)
    R(look - .7, -63, 1.4, 3, ink)
    if tongue:
        E(look, -59, 5.6, 4.8, ink)
        E(look, -57, 3.7, 3.25, (237, 121, 125))
        R(look - 0.65, -58, 1.2, 2.1, (181, 71, 86))
    else:
        _boca(E, A, boca, look, -60, 1.27, ink, True)

    if getattr(_fb, 'native_art', False) and s >= 0.43:
        E(look - 2, -68.1, 1.7, 0.8, (255, 226, 169))
        for x, y in ((-10.6, -65), (-14, -63), (-9.2, -62), (9.8, -65), (13.1, -63), (8.8, -62)):
            E(look + x, y, 0.81, 0.75, ear_glint)
        for x in (-13, 10):
            E(x, -6 - max(0, (-1 if x < 0 else 1) * paw), 1.4, 0.75, BRANCO)
    if doente:
        termometro(cx + 37 * s, pe - 57 * s)
    return head - 76 * s, head - 103 * s, 38 * s, [
        (cx + x * s, head + y * s) for x, y, _ in eyes]


def uses_pose_animation(id):
    info = zoo_registry.ANIMALS.get(id)
    return id == 'cachorro' or bool(info and info.get('animated') is True)


def _animal_plugin(id, cx, pe, olhos, boca, doente, s, ol, pip_state=None, motion=None):
    """Universal Zoo renderer, used for ALL future /zoo/animals/<id> packs."""
    info = zoo_registry.ANIMALS.get(id)
    fn = zoo_registry.renderer(id) if info else None
    if fn is None:
        return capi(cx, pe, olhos, boca, doente, s, ol)
    ring = tuple(info.get('ring', (40, 35, 40)))
    E, P, R, A = _rel(cx, pe, s, ol, lambda color: ring)
    try:
        tile = None
        if id == 'pip' and pip_state is not None and _T is None:
            try:
                from zoo.pip import eyes as native_eyes
                tile_dst, tile_screen_w, tile_screen_h = _fb, W, H
                if getattr(_fb, 'native_art', False):
                    # The native C rasterizer owns these exact panel pixels.
                    # Bypass logical blit so the eyes are not upscaled twice.
                    tile_dst = _fb.fb
                    tile_screen_w, tile_screen_h = _fb.width, _fb.height
                    x = _fb.map_x(cx - 27 * s)
                    y = _fb.map_y(pe - 94 * s)
                    w = _fb.map_x(cx + 27 * s) - x
                    h = _fb.map_y(pe - 62 * s) - y
                else:
                    w, h = ri(54 * s), ri(32 * s)
                    x, y = ri(cx - w / 2), ri(pe - 94 * s)
                tile = native_eyes.try_tile(tile_dst, x, y, w, h, olhos,
                                            pip_state[0], pip_state[1],
                                            tile_screen_w, tile_screen_h)
            except (ImportError, OSError, ValueError, MemoryError, AttributeError):
                pass
        if tile is None:
            if info.get('animated') is True:
                # Snap both edges on the destination's actual pixel grid;
                # native AMOLED keeps fractional coordinates until mapping.
                native_art = getattr(_fb, 'native_art', False)

                def sprite_rect(dx, dy, w, h, color):
                    x0, y0 = cx + dx * s, pe + dy * s
                    x1, y1 = x0 + w * s, y0 + h * s
                    if _T and _T[4]:
                        rect(x0, y0, x1 - x0, y1 - y0, color)
                        return
                    if _T:
                        x0, y0 = _p(x0, y0)
                        x1, y1 = _p(x1, y1)
                    if not native_art:
                        x0, x1, y0, y1 = ri(x0), ri(x1), ri(y0), ri(y1)
                    if x1 < x0:
                        x0, x1 = x1, x0
                    if y1 < y0:
                        y0, y1 = y1, y0
                    if x1 > x0 and y1 > y0:
                        _fb.fill_rect(x0, y0, x1 - x0, y1 - y0, C(color))
                points = fn(E, sprite_rect, P, A, olhos, boca, doente, motion=motion)
            else:
                points = fn(E, R, P, A, olhos, boca, doente)
        else:
            try:
                points = fn(E, R, P, A, olhos, boca, doente, draw_eyes=False)
                tile_dst.blit(tile, x, y, 0)
            except (AttributeError, OSError, TypeError, ValueError, MemoryError):
                points = fn(E, R, P, A, olhos, boca, doente)
        if not isinstance(points, (tuple, list)) or len(points) != 2:
            return capi(cx, pe, olhos, boca, doente, s, ol)
    except (ValueError, TypeError, AttributeError, MemoryError, OSError):
        return capi(cx, pe, olhos, boca, doente, s, ol)
    if doente and info.get('thermometer'):
        dx, dy = info['thermometer']
        termometro(cx + dx * s, pe + dy * s)
    return (pe + info['head'] * s, pe + info['top'] * s, info['half'] * s,
            [(cx + dx * s, pe + dy * s) for dx, dy in points])


def gato(cx, pe, olhos, boca, doente, s, ol):
    # Warm rim lighting separates the black coat from night and menu backgrounds.
    fur, shade, rim = (32, 27, 33), (58, 47, 56), (149, 108, 100)
    accent, cream = (212, 134, 128), (239, 210, 179)
    gold, sun = (225, 160, 62), (250, 197, 86)
    E, P, R, A = _rel(cx, pe, s, None, lambda c: rim if c == fur else None)
    tail = ((25, -23, 8, 8), (33, -36, 6, 15), (32, -49, 7, 6), (29, -53, 5, 5))
    for tx, ty, rx, ry in tail:
        E(tx, ty, rx + 1.8, ry + 1.8, rim)
    for tx, ty, rx, ry in tail:
        E(tx, ty, rx, ry, fur)
    E(0, -34, 24, 29, fur, 1)
    E(0, -40, 11, 13, shade)
    E(-10, -4, 9, 5, fur, 1); E(10, -4, 9, 5, fur, 1)
    R(-14, -5, 5, 1, shade); R(9, -5, 5, 1, shade)
    for flip in (-1, 1):
        def ear_poly(coords, col):
            P(0, -89, [v * flip if i % 2 == 0 else v
                        for i, v in enumerate(coords)], col)
        ear_poly((9, 11, 25, -15, 31, 9, 28, 15), rim)
        ear_poly((11, 12, 24, -12, 29, 9, 27, 14), fur)
        ear_poly((17, 4, 24, -6, 26, 6), accent)
    E(0, -72, 28, 24, fur, 1)
    A(0, -77, 22, 14, shade, 1, 1)
    E(0, -61, 11, 6, shade)
    cheek = ENJOADA if doente else accent
    E(-17, -64, 3.5, 2.1, cheek); E(17, -64, 3.5, 2.1, cheek)
    eyes = ((-12, -76, 7), (12, -76, 7))
    if olhos == 'susto':
        for ox, oy, k in eyes:
            E(ox, oy, 7, 8, sun); E(ox, oy, 3.8, 5, PRETO)
            E(ox + 2, oy - 3, 1.65, 1.65, BRANCO)
    else:
        _olhos(E, R, A, eyes, olhos, cream, fur, gold)
    P(0, -66, (-3.5, 0, 3.5, 0, 0, 3), accent)
    for flip in (-1, 1):
        for iy, vy in ((-66, -68), (-62, -61)):
            linha(cx + flip * 15 * s, pe + iy * s,
                  cx + flip * 32 * s, pe + vy * s, cream)
    _boca(E, A, boca, 0, -59, 0.95, cream, True)
    if doente:
        termometro(cx + 33 * s, pe - 59 * s)
    return pe - 72 * s, pe - 104 * s, 32 * s, [
        (cx + ox * s, pe + oy * s) for ox, oy, _ in eyes]


def et(cx, pe, olhos, boca, doente, s, ol):
    E, P, R, A = _rel(cx, pe, s, ol, lambda c: ET_ESC if c == ET else None)
    olc = ol(ET) if ol else ET_ESC
    P(0, -50, (-15, -1, 15, -1, 32, 49, -32, 49), olc)
    P(-12, -45, (1, -1, -28, 18, -21, 26), olc); P(12, -45, (-1, -1, 28, 18, 21, 26), olc)
    P(-12, -44, (0, 0, -26, 18, -20, 24), ET); P(12, -44, (0, 0, 26, 18, 20, 24), ET)
    P(0, -50, (-14, 0, 14, 0, 30, 48, -30, 48), ET)
    for dx in (-19, 0, 19):
        E(dx, -2, 11, 3, ET)
    R(-17, -22, 11, 2, ET_ESC); R(5, -28, 11, 2, ET_ESC); R(-6, -12, 13, 2, ET_ESC)
    R(-14, -104, 2, 18, ET_ESC); R(12, -104, 2, 18, ET_ESC)                # anteninhas
    E(-13, -106, 4.5, 4.5, ET_CL, 1); E(13, -106, 4.5, 4.5, ET_CL, 1)
    E(0, -70, 26, 24, ET, 1)
    bc = ENJOADA if doente else (250, 166, 170)
    E(-18, -61, 4, 2.5, bc); E(18, -61, 4, 2.5, bc)
    _olhos(E, R, A, ((-11, -71, 5.5), (11, -71, 5.5), (0, -83, 4.5)), olhos, PRETO, ET)
    _boca(E, A, boca, 0, -58, 0.75, PRETO)
    if doente:
        termometro(cx + 28 * s, pe - 62 * s)
    return pe - 70 * s, pe - 110 * s, 30 * s, [(cx + ox * s, pe + oy * s) for ox, oy, _ in ((-11, -71, 5.5), (11, -71, 5.5), (0, -83, 4.5))]


def sapinho(cx, pe, olhos, boca, doente, s, ol):
    E, P, R, A = _rel(cx, pe, s, ol, lambda c: SAPO_ESC if c == SAPO else None)
    E(-22, -4, 11, 5, SAPO_ESC, 1); E(22, -4, 11, 5, SAPO_ESC, 1)
    E(-15, -74, 13, 13, SAPO, 1); E(15, -74, 13, 13, SAPO, 1)
    E(0, -38, 35, 34, SAPO, 1); E(0, -24, 21, 17, SAPO_CL)
    E(-11, -6, 7, 4, SAPO_ESC, 1); E(11, -6, 7, 4, SAPO_ESC, 1)
    bc = ENJOADA if doente else (240, 150, 90)
    E(-24, -46, 6, 3.5, bc); E(24, -46, 6, 3.5, bc)
    _olhos(E, R, A, ((-15, -74, 9.5), (15, -74, 9.5)), olhos, PRETO, SAPO)
    if olhos == 'normal':
        E(-18, -70, 1.8, 1.8, BRANCO); E(12, -70, 1.8, 1.8, BRANCO)
    E(-3, -56, 1.2, 1.2, PRETO); E(3, -56, 1.2, 1.2, PRETO)
    _boca(E, A, boca, 0, -49, 1.5, PRETO)
    if doente:
        termometro(cx + 34 * s, pe - 56 * s)
    return pe - 46 * s, pe - 88 * s, 35 * s, [(cx + ox * s, pe + oy * s) for ox, oy, _ in ((-15, -74, 9.5), (15, -74, 9.5))]


# The retained Capigoshi drawers remain unchanged. Every extra animal is
# discovered at boot from zoo/animals/<id>/manifest.json; no per-animal edits.
ELENCO = zoo_registry.ELENCO
NOMES = zoo_registry.NOMES
_FUNCS = {'capi': capi, 'pato': pato, 'elefante': elefante, 'polvo': polvo,
          'calopsita': calopsita, 'cachorro': cachorro, 'gato': gato,
          'et': et, 'sapinho': sapinho}


FASES_VIDA = ('ovo', 'filhote', 'adulto', 'idoso', 'estrela')


def personagem(id, cx, pe, olhos='normal', boca='sorriso', doente=False, contorno=True, s=1.0, cru=False,
               fase='adulto', racha=False, grama=(46, 176, 96), pip_state=None, motion=None):
    """Desenha e devolve (centro da cabeca, topo, meia largura)."""
    if fase == 'ovo':
        return ovo(cx, pe, racha, grama, contorno,
                   s=s * globals().get('_port_pet_scale', 1.0))
    if not cru:
        s *= CHAR_SCALE * globals().get('_port_pet_scale', 1.0)
    if fase == 'filhote':
        s *= 0.62
    global olhos_ult
    # A sprite is an optional skin installed in /zoo/packs/<character-id>/.
    # Keep the procedural artist for missing/corrupt packs and direct stretches.
    # Whole-pose turns support packs by composing them before the transform.
    sprite_info = None
    if _T is None and id in ELENCO and not (id == "pip" and pip_state is not None):
        sprite_info = zoo_sprites.draw(_fb, id, cx, pe, s, olhos, boca, doente,
                                       disp_w=W, disp_h=H)
    if sprite_info is None:
        artist = _FUNCS.get(id)
        if artist is None:
            cab, topo, meia, olhos_pts = _animal_plugin(
                id, cx, pe, olhos, boca, doente, s, OL if contorno else None, pip_state, motion)
        elif id == 'cachorro':
            cab, topo, meia, olhos_pts = artist(
                cx, pe, olhos, boca, doente, s, OL if contorno else None, motion)
        else:
            cab, topo, meia, olhos_pts = artist(
                cx, pe, olhos, boca, doente, s, OL if contorno else None)
    else:
        cab, topo, meia, olhos_pts = sprite_info
    olhos_ult = [(_p(ex, ey) if _T else (ex, ey)) for ex, ey in olhos_pts]
    if fase == 'idoso':                       # sobrancelhas brancas e bengala
        for ex, ey in olhos_pts:
            rect(ex - 5, ey - 11, 10, 2, BRANCO)
        bx = cx + meia + 4
        rect(bx, pe - 38, 3, 38, MADEIRA)
        ell(bx + 1, pe - 40, 4, 3, MADEIRA)
    return cab, topo, meia


OVO = (250, 240, 222)


def ovo(cx, pe, racha=False, grama=(46, 176, 96), contorno=True, s=1.0):
    ell(cx, pe - 1, 30 * s, 6 * s, escuro(grama, 0.7))
    if contorno:
        ell(cx, pe - 26 * s, 25 * s, 32 * s, OL(OVO))
    ell(cx, pe - 26 * s, 24 * s, 31 * s, OVO)
    for dx, dy, r in ((-8, -38, 4), (9, -30, 3), (-3, -16, 3), (12, -14, 2)):
        ell(cx + dx * s, pe + dy * s, r * s, r * s, (214, 190, 160))
    if racha:
        p = ((-8, -30), (-3, -26), (-7, -22), (0, -18), (-4, -14))
        for i in range(len(p) - 1):
            linha(cx + p[i][0] * s, pe + p[i][1] * s, cx + p[i + 1][0] * s, pe + p[i + 1][1] * s, INK)
    return pe - 30 * s, pe - 58 * s, 24 * s


def estrela_nome(nome):
    """Despedida: o bichinho vira estrela com o nome no ceu."""
    poly(120, 66, (0, -9, 2, -2, 9, 0, 2, 2, 0, 9, -2, 2, -9, 0, -2, -2), AMARELO)
    px(112, 58, BRANCO); px(129, 75, BRANCO)
    if _medir_texto_jogo(nome) is not None:
        texto_jogo(nome, 120 - len(nome) * 4, 82, CREME, 1, (0, 80, W, 0))
    else:
        texto(nome, 120 - len(nome) * 4, 82, CREME)


def estrelas_antigas(n, t):
    """Os bichinhos que ja foram, brilhando um pouco mais forte a noite."""
    for i in range(min(n, 12)):
        x, y = 24 + (i * 67) % 192, 40 + (i * 29) % 70
        r = 2 if (t // 700 + i) % 4 else 1
        poly(x, y, (0, -r - 2, 1, -1, r + 2, 0, 1, 1, 0, r + 2, -1, 1, -r - 2, 0, -1, -1), AMARELO)


def sombra(cx, ph, rx=20):
    ell(cx, FEET + 1, rx, 3, ph['grama_e'])


# ------------------------------------------------------------ personagem vivo (movimentos e efeitos)
olhos_ult = []
HTOP = zoo_registry.HTOP
AZUL_L = (110, 180, 250)


def _texto_sombra(s, x, y, c, esc=1):
    texto(s, x + 1, y + 1, escuro(c, 0.3), esc)
    texto(s, x, y, c, esc)


def _coracaozinho(x, y, c):
    ell(x - 2, y, 2, 2, c); ell(x + 2, y, 2, 2, c); poly(x, y + 1, (-4, 0, 4, 0, 0, 4), c)


def _estrela4(x, y, c):
    rect(x - 1, y - 3, 2, 6, c); rect(x - 3, y - 1, 6, 2, c)


def _nota(x, y, c):
    ell(x - 2, y + 4, 3, 2.5, c); rect(x, y - 6, 2, 10, c); rect(x, y - 6, 5, 2, c)


def _fx_antes(f, X, base, bx):
    if f == 'buraco':
        ell(X, base + 1, 24, 5, (96, 62, 32)); ell(X, base + 1, 19, 3, (52, 34, 18))
    elif f == 'flor':
        x, y, v = ri(bx + 36), base - 17, (40, 140, 70)
        vl(x, y, 17, v); ell(x + 3, base - 7, 3, 1.5, v)
        for dx, dy in ((-3, 0), (3, 0), (0, -3), (0, 3)):
            ell(x + dx, y + dy, 2.5, 2.5, (244, 130, 170))
        ell(x, y, 1.8, 1.8, AMARELO)


def _fx_depois(f, r, t, ms, base):
    cx, top, head, half = r['cx'], r['top'], r['head'], r['half']
    if f == 'notas':
        for i in range(2):
            q = ((ms / 1400) + i * 0.5) % 1
            x, y = cx + (1 if i else -1) * (half + 6 + q * 6), top + 12 - q * 26
            _nota(x + 1, y + 1, INK); _nota(x, y, CREME)
    elif f == 'coracoes':
        for i in range(2):
            q = ((ms / 1200) + i * 0.5) % 1
            x, y = cx + (1 if i else -1) * (half * 0.6 + 4) + math.sin(q * 6) * 2, top + 4 - q * 22
            _coracaozinho(x, y + 1, escuro(STAT['alegria'], 0.5)); _coracaozinho(x, y, STAT['alegria'])
    elif f == 'estrelas':
        for i in range(3):
            a = t / 260 + i * 2.094
            x, y = cx + math.cos(a) * half * 0.85, top + 5 + math.sin(a) * 4
            _estrela4(x + 1, y + 1, escuro(AMARELO, 0.5)); _estrela4(x, y, AMARELO)
    elif f == 'lagrimas':
        for ex, ey in r['eyes'][:2]:
            sd = -1 if ex < cx else 1
            for j in range(2):
                q = ((ms / 650) + j * 0.5) % 1
                ell(ex + sd * (3 + q * 3), ey + 3 + q * 16, 1.5, 2.2, AZUL_L)
    elif f == 'lagrima':
        ex, ey = r['eyes'][0] if r['eyes'] else (cx - 8, head)
        ell(ex - 4, ey + 3, 1.5, 2, AZUL_L)
    elif f == 'poeira':
        q = (ms % 700) / 700
        for sd in (-1, 1):
            ell(cx + sd * (half * 0.8 + q * 12), base - 2 - q * 3, 5 - q * 2, 3.5 - q * 1.5, (232, 222, 200))
    elif f == 'terra':
        for i in range(6):
            q = ((ms / 520) + i / 6) % 1
            sd = 1 if i % 2 else -1
            rect(cx + sd * (12 + q * 30), base - 3 - math.sin(q * math.pi) * 24, 3, 3, (120, 78, 40))
    elif f == 'exclama':
        _texto_sombra('!', cx + half * 0.5 + 2, top - 20, VERMELHO, 2)
    elif f == 'interroga':
        _texto_sombra('?', cx + half * 0.4, top - 20, CREME, 2)
    elif f == 'espirro':
        d = -1 if r['flip'] < 0 else 1
        for i in range(7):
            q = ((ms / 380) + i / 7) % 1
            rect(cx + d * (10 + q * 34), head + 8 + (i - 3) * q * 3, 2, 2, (210, 235, 255))
    elif f == 'zz':
        z = (t // 450) % 3
        _texto_sombra('z', cx + half + z * 4, top - 4 - z * 7, CREME, 2)
    elif f == 'frio':
        c = (160, 210, 255)
        for sd in (-1, 1):
            for j in range(3):
                if (t // 150 + j) % 2:
                    rect(cx + sd * (half + 4 + j * 3) - (3 if sd < 0 else 0), head - 4 + j * 8, 3, 1, c)
        q = (ms % 1100) / 1100
        if q < 0.6:
            ell(cx + 6 + q * 10, head + 10 - q * 8, 2 + q * 4, 1.5 + q * 2.5, (235, 244, 255))
    elif f == 'brilho':
        for i in range(4):
            a = i * 1.57 + 0.6
            if (t // 120 + i) % 2:
                _estrela4(cx + math.cos(a) * (half + 8), top + 24 + math.sin(a) * (half + 4), BRANCO)
    elif f == 'confete':
        cores = (VERMELHO, AMARELO, STAT['energia'], STAT['saude'], STAT['alegria'])
        for i in range(10):
            q = ((ms / 1300) + i * 0.1) % 1
            rect(cx + ((i * 37) % 64 - 32) + math.sin(q * 6 + i) * 4, top - 24 + q * 60, 3, 2, cores[i % 5])
    elif f == 'ha':
        for i in range(2):
            q = ((ms / 800) + i * 0.5) % 1
            _texto_sombra('ha', cx + half + 2 if i else cx - half - 18, top + 10 - q * 14, CREME)
    elif f == 'hic':
        _texto_sombra('hic', cx + half - 4, top - 2, CREME)
    elif f == 'bafo':
        x0, y0, c = ri(cx - 14), ri(head + 2), C((236, 242, 248))
        for j in range(12):
            for i in range(j & 1, 28, 2):
                _fb.pixel(x0 + i, y0 + j, c)
    elif f == 'achado':
        y = top - 14
        ell(cx, y, 7, 7, escuro(AMARELO, 0.6)); ell(cx, y, 6, 6, AMARELO)
        rect(cx - 1, y - 3, 2, 6, claro(AMARELO, 0.6))
        if (t // 150) % 2:
            _estrela4(cx + 9, y - 6, BRANCO)


def recobrir_chao(ph, x0, x1, base, X, t):
    """'Esconder': repinta o chao abaixo dos pes por cima do personagem (o framebuf nao recorta)."""
    x0, x1 = max(0, ri(x0)), min(W, ri(x1))
    y0 = base + 2
    rect(x0, y0, x1 - x0, 240 - y0, ph['grama'])
    rect(x0, 240, x1 - x0, H - 240, ph['grama_e'])
    ell(X, base + 1, 24, 5, (96, 62, 32), True, 2); ell(X, base + 1, 19, 3, (52, 34, 18), True, 2)
    if x1 > 166:
        lago = ph['lago']
        ell(202, 214, 35, 10, OL(lago)); ell(202, 214, 34, 9, lago)
    for x in (12, 60, 118, 176, 226):
        if x0 - 6 < x < x1 + 6:
            capim(x, 258, ph['grama'], 1.4)


_ROLL_W, _ROLL_H = 120, 136
_ROLL_CX, _ROLL_FEET = 60, 123
_ROLL_KEY = 0x1FF8  # wire-order RGB565 magenta (not in the game palettes)
_roll_buf = _roll_fb = _roll_native = None


def _paint_roll(dst, src, x, y, kx, ky, cs, sn, pivot, sx0, sy0, sx1, sy1):
    # All geometry remains logical, but sample and paint at the target's
    # actual pixel pitch. The physical tile has the same aspect as its canvas.
    native = getattr(dst, 'native_art', False)
    dx, dy = (dst.sx, dst.sy) if native else (1, 1)
    sw, sh = (dst.width, dst.height) if native else (W, H)
    a_sx, a_sy = (src.sx, src.sy) if getattr(src, 'native_art', False) else (1, 1)
    src_pixels = src.fb if a_sx != 1 or a_sy != 1 else src
    dst_pixels = dst.fb if native else dst
    corners = []
    for tx, ty in ((sx0, sy0), (sx0, sy1), (sx1, sy0), (sx1, sy1)):
        u = (tx - _ROLL_CX) * kx
        v = y + (ty - _ROLL_FEET) * ky - pivot
        corners.append(((x + u * cs - v * sn) * dx,
                        (pivot + u * sn + v * cs) * dy))
    left = max(0, int(math.floor(min(c[0] for c in corners))) - 1)
    right = min(sw, int(math.ceil(max(c[0] for c in corners))) + 1)
    top = max(0, int(math.floor(min(c[1] for c in corners))) - 1)
    bottom = min(sh, int(math.ceil(max(c[1] for c in corners))) + 1)
    if left >= right or top >= bottom:
        return
    # Inverse nearest-neighbour. One source lookup gives color and coverage,
    # so independently rounded parts can never create compositing gaps.
    step_x = ri(cs * a_sx / (kx * dx) * 4096)
    step_y = ri(-sn * a_sy / (ky * dx) * 4096)
    start_x = _ROLL_CX + cs * (left / dx - x) / kx
    start_y = _ROLL_FEET + (pivot - y - sn * (left / dx - x)) / ky
    if src_pixels is not src:
        sx0, sx1 = src.map_x(sx0), src.map_x(sx1)
        sy0, sy1 = src.map_y(sy0), src.map_y(sy1)
    get_pixel, fill = src_pixels.pixel, dst_pixels.fill_rect
    # The host Pillow fixture returns RGB tuples, MicroPython returns words.
    probe = get_pixel(0, 0)
    native_words = type(probe) is int
    for py in range(top, bottom):
        row = py / dy - pivot
        a = ri((start_x + sn * row / kx) * a_sx * 4096) + 2048
        b = ri((start_y + cs * row / ky) * a_sy * 4096) + 2048
        run, run_x = _ROLL_KEY, left
        for px in range(left, right):
            tx, ty = a >> 12, b >> 12
            color = _ROLL_KEY
            if sx0 <= tx < sx1 and sy0 <= ty < sy1:
                sample = get_pixel(tx, ty)
                if native_words:
                    color = sample
                elif isinstance(sample, tuple):
                    color = C(sample)
            if color != run:
                if run != _ROLL_KEY:
                    fill(run_x, py, px - run_x, 1, run)
                run, run_x = color, px
            a += step_x
            b += step_y
        if run != _ROLL_KEY:
            fill(run_x, py, right - run_x, 1, run)


def _personagem_rolado(id, x, y, kx, ky, rot, pivot, olhos, boca, doente,
                       fase, pip_state, motion):
    global _roll_buf, _roll_fb, _roll_native, _fb, olhos_ult
    if not 0.25 <= abs(kx) <= 2 or not 0.25 <= abs(ky) <= 2:
        return None
    old_fb = _fb
    try:
        if getattr(old_fb, 'native_art', False):
            if _roll_native is None:
                _roll_native = old_fb.new_tile(_ROLL_W, _ROLL_H)
            tile = _roll_native
        else:
            if _roll_fb is None:
                buf = bytearray(_ROLL_W * _ROLL_H * 2)
                fb = framebuf.FrameBuffer(buf, _ROLL_W, _ROLL_H, framebuf.RGB565)
                _roll_buf, _roll_fb = buf, fb
            tile = _roll_fb
        tile.fill(_ROLL_KEY)
        _fb = tile
        cab, topo, meia = personagem(id, _ROLL_CX, _ROLL_FEET, olhos, boca,
                                     doente, fase=fase, pip_state=pip_state, motion=motion)
    except (MemoryError, AttributeError, ValueError):
        return None
    finally:
        _fb = old_fb
    # Include visual details (ears, horns, whiskers, gear) outside the anchor
    # box. If a third-party skin exceeds this tile, keep its ordinary pose.
    sx0 = int(math.floor(_ROLL_CX - meia - 17))
    sx1 = int(math.ceil(_ROLL_CX + meia + 17))
    sy0 = int(math.floor(topo - 15))
    sy1 = _ROLL_FEET + 11
    if sx0 < 0 or sx1 > _ROLL_W or sy0 < 0 or sy1 > _ROLL_H:
        return None
    cs, sn = math.cos(rot), math.sin(rot)
    _paint_roll(old_fb, tile, x, y, kx, ky, cs, sn, pivot, sx0, sy0, sx1, sy1)
    transformar(x, y, kx, ky, rot, pivot)
    try:
        olhos_ult = [_p(x + ex - _ROLL_CX, y + ey - _ROLL_FEET) for ex, ey in olhos_ult]
        cab = _p(x, y + cab - _ROLL_FEET)[1]
        topo = _p(x, y + topo - _ROLL_FEET)[1]
    finally:
        sem_transformar()
    return cab, topo, meia


def personagem_vivo(id, cx, pe, lp, ph, t, olhos, boca, doente=False, fase='adulto', base=FEET, pip_state=None, motion=None):
    """Desenha o personagem com a pose do movimento (lp) e os efeitos. Devolve dict com
    cx, top, head, half, eyes e flip, ja transformados."""
    sx, sy, fl = lp.get('sx', 1), lp.get('sy', 1), lp.get('flip', 1)
    alt = HTOP.get(id, 75) * (0.62 if fase == 'filhote' else 1)
    X = cx + lp.get('dx', 0)
    hid = lp.get('hide', 0) * alt
    Y = pe + lp.get('dy', 0) + hid
    fx = lp.get('fx', ())
    ms = lp.get('ms', 0)
    k = max(0.35, 1 + min(0, lp.get('dy', 0)) / 45)
    ell(X, base + 1, max(4, ri((12 if fase == 'filhote' else 20) * k * max(sx, 0.6))), 3, ph['grama_e'])
    for f in fx:
        _fx_antes(f, X, base, cx)
    rot = lp.get('rot', 0) * fl
    # Exact closing pose: don't resample an already upright pose on a
    # slightly different physical grid at 360°.
    if rot and abs(rot % (2 * math.pi)) < 1e-7:
        rot = 0
    cy = Y - alt * 0.45 * sy
    # A directional animation already faces the walking direction.
    draw_flip = 1 if motion and motion[0] in ('walk-right', 'walk-left') else fl
    rolled = (_personagem_rolado(id, X, Y, draw_flip * sx, sy, rot, cy, olhos,
                                 boca, doente, fase, pip_state, motion) if rot else None)
    if rolled is not None:
        cab, topo, meia = rolled
    else:
        # A failed tile allocation degrades to a coherent upright pose,
        # not the old approximation that split a rotating body into pieces.
        transformar(X, Y, draw_flip * sx, sy)
        try:
            cab, topo, meia = personagem(id, X, Y, olhos, boca, doente, fase=fase,
                                         pip_state=pip_state, motion=motion)
            if _T:
                topo = _p(X, topo)[1]
                cab = _p(X, cab)[1]
        finally:
            sem_transformar()
    if hid > 0:
        recobrir_chao(ph, X - 48, X + 48, base, X, t)
    r = {'cx': X, 'top': topo, 'head': cab, 'half': meia * sx, 'eyes': olhos_ult, 'flip': fl, 'pe': Y}
    for f in fx:
        _fx_depois(f, r, t, ms, base)
    return r


# ------------------------------------------------------------ visitantes e efeitos
def passarinho(x, y, t):
    az = (70, 140, 230)
    ell(x, y, 7, 5, az); ell(x + 6, y - 4, 4, 4, az); px(x + 7, y - 5, INK)
    poly(x + 9, y - 4, (0, 0, 4, 1, 0, 2), AMARELO)
    asa = -4 if (t // 120) % 2 else 2
    ell(x - 1, y + asa / 2, 5, 2, (40, 100, 190))


def tartaruga(x, y, t):
    p = 1 if (t // 250) % 2 else 0
    v = (120, 180, 90)
    ell(x - 7, y + p, 3, 2, v); ell(x + 7, y + 1 - p, 3, 2, v); ell(x - 13, y - 3, 4, 3, v)
    px(x - 15, y - 4, INK)
    ell(x, y - 2, 11, 8, (60, 130, 60), True, 1); ell(x, y - 4, 5, 3, (90, 160, 80))


def borboleta(x, y, t):
    ab = 2 + int(3 * abs(math.sin(t / 90)))
    r = (240, 110, 170)
    ell(x - ab, y - 2, ab, 4, r); ell(x + ab, y - 2, ab, 4, r)
    ell(x - ab, y + 3, ab - 1, 3, (250, 180, 60)); ell(x + ab, y + 3, ab - 1, 3, (250, 180, 60))
    vl(x, y - 4, 9, INK)


def sapo(x, y, t):
    y -= int(abs(math.sin(t / 200)) * 6)
    v = (80, 170, 60)
    ell(x, y, 8, 5, v); ell(x - 4, y - 5, 3, 3, v); ell(x + 4, y - 5, 3, 3, v)
    px(x - 4, y - 5, INK); px(x + 4, y - 5, INK)


def vagalumes(t):
    for i in range(7):
        if (t // 300 + i) % 3:
            rect(ri(30 + i * 30 + 10 * math.sin(t / 700 + i)), ri(120 + 30 * math.sin(t / 900 + i * 2)),
                 2, 2, (255, 250, 120))


def coracao(x, y, c=(255, 80, 120)):
    ell(x - 3, y, 3, 3, c); ell(x + 3, y, 3, 3, c)
    poly(x, y, (-6, 1, 6, 1, 0, 8), c)


def pilula(x, y):
    ell(x - 3, y, 4, 3, VERMELHO); ell(x + 3, y, 4, 3, BRANCO)


def bolhas(x, y, t, c):
    for i in range(6):
        a = t / 160 + i
        ell(x + math.cos(a) * 40, y + math.sin(a * 1.3) * 25, 3, 3, c, False)


def agua_nado(cx, meia, ph, t):
    lago = ph['lago']
    ell(cx, 214, meia + 8, 8, lago)
    for i in range(4):
        a = t / 210 + i * 1.4
        ox, oy = ri(cx + math.cos(a) * (12 + i * 3)), ri(213 + math.sin(a * 1.5) * 3)
        if 168 < ox < 238:
            ell(ox, oy, 3 + i, 2, claro(lago, 0.4), False)


def rastro(cx, dirx):
    for i in range(3):
        bx, comp = ri(cx - dirx * (17 + i * 7)), 6 + i * 4
        if 0 < bx < W - comp:
            hl(bx, 193 - i * 6, comp, (255, 228, 140))


def cocos(n):
    for i in range(n):
        x = 24 + i * 16
        ell(x, 211, 5, 4, COCO); ell(x, 206, 3, 3, COCO)


# ------------------------------------------------------------ icones
def icone_hud(k, x, y, c):
    if k == 'fome':
        rect(x + 1, y + 2, 1, 6, c); rect(x + 3, y, 2, 8, c); rect(x + 6, y + 2, 1, 6, c)
    elif k == 'alegria':
        ell(x + 2, y + 2, 2, 2, c); ell(x + 6, y + 2, 2, 2, c); poly(x, y, (0, 3, 8, 3, 4, 8), c)
    elif k == 'energia':
        poly(x, y, (4, 0, 8, 0, 5, 3, 8, 3, 2, 8, 3, 4, 0, 4), c)
    else:
        rect(x + 3, y, 2, 8, c); rect(x, y + 3, 8, 2, c)


def icone_botao(i, cx, cy, mono=None):
    if i == 0:
        # Fork and knife, not grass: a generic feeding action for every pet.
        c = mono or CREME
        # Fork: four tines and a central handle.
        for dx in (-9, -6, -3, 0):
            rect(cx + dx, cy - 9, 1, 8, c)
        rect(cx - 9, cy - 2, 10, 2, c)
        rect(cx - 5, cy, 2, 10, c)
        # Knife: flat edge, angled tip, full-height handle.
        poly(cx + 5, cy - 9, (0, 0, 6, 0, 6, 11, 3, 11), c)
        rect(cx + 8, cy + 1, 3, 9, c)
    elif i == 1:
        # Heart identifies the tactile affection / petting button.
        coracao(cx, cy - 4, mono or STAT['alegria'])
    elif i == 2:
        a = mono or (90, 170, 235)
        ell(cx, cy + 3, 6, 6, a); poly(cx, cy, (-6, 3, 6, 3, 0, -9), a); ell(cx - 2, cy + 3, 1.5, 1.5, BRANCO)
    else:
        ell(cx - 3, cy, 4, 3, mono or VERMELHO); ell(cx + 3, cy, 4, 3, BRANCO)


def icone_balao(k, x, y):
    if k == 'capim':
        capim(x, y + 7, (30, 124, 66), 1.1)
    elif k == 'zzz':
        texto('z', x - 7, y - 1, STAT['energia']); texto('z', x, y - 6, STAT['energia'])
    elif k == 'coracao':
        c = STAT['alegria']
        ell(x - 3, y - 2, 3.5, 3.5, c); ell(x + 3, y - 2, 3.5, 3.5, c); poly(x, y - 1, (-6.5, 0, 6.5, 0, 0, 7), c)
    elif k == 'bola':
        icone_botao(1, x, y)
    elif k == 'banho':
        icone_botao(2, x, y)
    elif k == 'remedio':
        icone_botao(3, x, y)
    elif k == 'peixe':
        c = (240, 140, 90)
        ell(x - 2, y, 7, 4, c); poly(x + 4, y, (0, 0, 6, -5, 6, 5), c); px(x - 6, y - 1, INK)
    elif k == 'nota':
        ell(x - 2, y + 4, 3, 2.5, INK); vl(x, y - 6, 10, INK); rect(x, y - 6, 5, 2, INK)


# ------------------------------------------------------------ baloes
def iniciar_frame_baloes():
    """Invalidate the previous speech hitbox before a new game frame."""
    global _speech_bounds
    _speech_bounds = None


def balao_toque(x, y):
    """Only taps on a visible speech balloon dismiss it; not pet/UI taps."""
    r = _speech_bounds
    return r is not None and r[0] <= x < r[2] and r[1] <= y < r[3]


def fala(s, cx, top):
    """Speech balloon. '|' separates lines; use readable 16px ES3C28P text."""
    global _speech_bounds
    L = s.split('|')
    # The 12px ES3C28P label projection is too jagged in long speech.
    # esc=2 in that port selects the original 16px Noto body face;
    # V1 stays on esc=1 (already drawn at its native panel resolution).
    speech_esc = 2 if globals().get('_port_typography') is not None else 1
    sizes = ([_medir_texto_jogo(l, speech_esc) for l in L]
             if _measure_game_text is not None else ())
    native = sizes and all(sizes)
    if native:
        w = max(a[0] for a in sizes) + 14
        line_h = max(a[1] for a in sizes) + 1
        h = len(L) * line_h + 6
        native = w <= W - 16
    if not native:
        w = max(len(l) for l in L) * 8 + 12
        line_h = 10
        h = len(L) * line_h + 6
    x = ri(max(8, min(W - 8 - w, cx - w / 2)))
    y = ri(top - h - 8)
    if native:
        y = max(2, y)
    # Include the speech tail; clip to the logical 240x284 touch viewport.
    _speech_bounds = (max(0, x - 2), max(0, y - 2),
                      min(W, x + w + 2), min(H, y + h + 8))
    tx = ri(max(x + 8, min(x + w - 8, cx)))
    rrect(x - 1, y - 1, w + 2, h + 2, 4, BOL_OL); poly(tx, y + h, (-5, 0, 5, 0, 0, 7), BOL_OL)
    rrect(x, y, w, h, 3, CREME); poly(tx, y + h - 1, (-4, 0, 4, 0, 0, 6), CREME)
    for i, l in enumerate(L):
        lx = x + (w - (sizes[i][0] if native else len(l) * 8)) // 2
        if native:
            ly = y + 3 + i * line_h
            texto_jogo(l, lx, ly, TEXTO, speech_esc, (x, ly, w, line_h))
        else:
            texto(l, lx, y + 4 + i * line_h, TEXTO)


def pensamento(k, cx, top, t):
    bx = min(W - 26, cx + 30)
    by = top - 22 + ri(math.sin(t / 500))
    for x, y, r in ((cx + 12, top - 2, 2), (cx + 19, top - 8, 3)):
        ell(x, y, r + 1, r + 1, BOL_OL); ell(x, y, r, r, CREME)
    rrect(bx - 17, by - 14, 34, 28, 11, BOL_OL); rrect(bx - 16, by - 13, 32, 26, 10, CREME)
    icone_balao(k, bx, by)


def grito(s, cx, top, t):
    global _speech_bounds
    size = _medir_texto_jogo(s, 2)
    # Leave room for the spiked outline and never center a clipped label.
    if size is not None and size[0] > W - 44:
        size = None
    w, h = (size[0] + 24, size[1] + 12) if size else (len(s) * 16 + 22, 30)
    x = ri(max(10 + w / 2, min(W - 10 - w / 2, cx)))
    y = ri(top - 18)
    # Include the animated spikes (up to 1.3x nominal radius).
    _speech_bounds = (max(0, ri(x - w * 0.6 - 4)),
                      max(0, ri(y - h * 0.75 - 4)),
                      min(W, ri(x + w * 0.6 + 4)),
                      min(H, ri(y + h * 0.75 + 4)))
    j = (t // 140) % 2
    pts, pts_ol = [], []
    for i in range(18):
        a = i / 18 * 2 * math.pi + j * 0.17
        r = 1 if i % 2 else 1.3
        px_, py_ = math.cos(a) * w / 2 * r * 0.82, math.sin(a) * h / 2 * r
        pts += (px_, py_); pts_ol += (px_ * 1.08, py_ * 1.08)
    poly(x, y, pts_ol, BOL_OL); poly(x, y, pts, AMARELO)
    if size is not None:
        texto_jogo(s, x - size[0] // 2, y - size[1] // 2, TEXTO, 2,
                   (x - w // 2, y - h // 2, w, h))
    else:
        texto(s, x - len(s) * 8, y - 7, TEXTO, 2)


def chamado(k, cx, top, meia, t, urgente=False):
    x = ri(min(W - 24, cx + meia + 4))
    y = ri(top + 8 + (t // 400) % 2)
    ol = VERMELHO if urgente else BOL_OL
    ell(x, y, 14, 13, ol); poly(x - 6, y + 8, (0, 0, 8, 0, -6, 9), ol)
    ell(x, y, 13, 12, CREME); poly(x - 5, y + 7, (0, 0, 6, 0, -5, 7), CREME)
    icone_balao(k, x, y)
    if urgente:
        ell(x + 11, y - 10, 5, 5, VERMELHO); texto('!', x + 8, y - 14, BRANCO)


def sistema(s, native=None):
    if native is not None and native(s, C(TRAY), C(CREME)):
        return
    w = len(s) * 8 + 20
    x = ri((W - w) / 2)
    rrect(x, 36, w, 18, 9, TRAY)
    texto(s, x + 10, 41, CREME)


def bateria_fraca(t):
    """Bateria vermelha piscando no canto de cima, fora da curva do vidro."""
    if (t // 500) % 2:
        return
    x, y = 194, 34
    rrect(x - 2, y - 2, 30, 16, 4, TRAY)
    _fb.rect(x, y, 22, 12, C(VERMELHO))
    _fb.rect(x + 1, y + 1, 20, 10, C(VERMELHO))
    rect(x + 22, y + 4, 3, 4, VERMELHO)
    rect(x + 3, y + 3, 4, 6, VERMELHO)


# ------------------------------------------------------------ Pet: HUD em bandeja
MEDIDORES = ('fome', 'alegria', 'energia', 'saude')


def hud_pet(valores):
    rect(0, 224, W, H - 224, TRAY)
    for i, k in enumerate(MEDIDORES):
        x = 30 + i * 46
        v = valores[k]
        icone_hud(k, x, 229, CREME)
        rect(x + 11, 231, 29, 4, TRAY_BAR)
        rect(x + 11, 231, ri(29 * v / 100), 4, VERMELHO if v < 25 else STAT[k])
    for i in range(4):
        x = 28 + i * 46
        rrect(x, 244, 42, 30, 7, TRAY_BTN)
        icone_botao(i, x + 21, 259)


def botao_pet(x, y):
    """Indice do botao tocado (0 a 3) ou None."""
    if y >= 240 and 28 <= x < 212:
        return min(3, (x - 28) // 46)
    return None


# ------------------------------------------------------------ menu de ajustes
MENU_FUNDO = 272
MODOS = (('pet', 'Забота'), ('companion', 'Сам'), ('explore', 'Гуляшки'))
MENU_MODE_X, MENU_MODE_STEP, MENU_MODE_W = 20, 68, 64
MENU_MODE_Y, MENU_MODE_H = 40, 30
VEL_MIN = {1: 30, 2: 15, 3: 10}
AJUSTES_ROT = ('-1 мин', '-1 ч', '+1 ч', '+1 мин')
AJUSTES_MIN = (-1, -60, 60, 1)
MENU_CLOCK_X, MENU_CLOCK_STEP, MENU_CLOCK_W = 16, 53, 49


def _seg(x, y, w, h, rot, ligado, fundo=TRAY_BTN, escrever=None):
    rrect(x, y, w, h, 6, ACC if ligado else fundo)
    (escrever or texto)(rot, x + ri((w - len(rot) * 8) / 2), y + ri((h - 8) / 2),
                        INK if ligado else CREME)


def alca():
    rrect(106, 3, 28, 4, 2, CREME)


def _menu_es3(borda, modo, id, hora_modo, vel, relogio, som_ligado,
              pendente, confirma, legenda, wifi, menu_text, pressed=None):
    """Fixed 240x272 layout for ES3C28P, not shared with IPS/AMOLED.

    The old sheet painted three procedural animals on *every* animation
    frame, overlapping 14px buttons with a 15px font. Names replace
    expensive previews. All touch rectangles match _menu_es3_toque().
    """
    o = borda - MENU_FUNDO

    def label(s, x, y, color=CREME, esc=1):
        if menu_text is None or not menu_text(s, ri(x), ri(y), C(color), esc):
            texto(s, x, y, color, esc)

    def center(s, x, y, w, h, color=CREME, large=False):
        sz = 2 if large else 1
        # The port's compact Noto is 15px high. Its layout should not
        # expand to 16px just because a button is 24-30px high.
        baseline = y + (h - (16 if large else 15)) // 2
        if menu_text is None or not menu_text(
                s, ri(x), ri(baseline), C(color), sz,
                (ri(x), ri(baseline), ri(w), 0)):
            texto(s, x + max(2, (w - len(s) * 8 * sz)//2),
                  baseline, color, sz)

    def button(s, x, y, w, h, active=False, fill=TRAY_BTN, held=False):
        # The selected item stays orange; a touch shows a brief white frame.
        rrect(x, o+y, w, h, 5, BRANCO if held else (ACC if active else fill))
        if held:
            rrect(x+2, o+y+2, w-4, h-4, 4, ACC if active else fill)
        elif active:
            # Solid left marker differentiates the current choice from a tap.
            rect(x+2, o+y+6, 3, h-12, BRANCO)
        center(s, x, o+y, w, h, INK if active else CREME)

    rect(0, o, W, MENU_FUNDO, TRAY)
    center('Настройки', 8, o+3, 137, 27, BRANCO, large=True)
    button('В игру', 153, 4, 77, 26, False, held=pressed == ('fechar', None))

    label('Режим', 13, o+29)
    for i, (mid, name) in enumerate(MODOS):
        button(name, 12 + i*73, 47, 68, 28, modo == mid,
               held=pressed == ('modo', mid))

    label('Питомец', 13, o+78)
    button('<', 12, 96, 42, 33, held=pressed == ('personagem', -1))
    show = pendente or id
    name = NOMES.get(show, show)
    # A pet name is an actual selectable card, not an inert grey label.
    button(name + ('?' if pendente else ''), 59, 96, 122, 33, True,
           held=pressed == ('cartao', None))
    button('>', 186, 96, 42, 33, held=pressed == ('personagem', 1))

    if confirma:
        rrect(8, o+138, 224, 97, 7, TRAY_BTN)
        center('Сменить друга?' if confirma == 'trocar'
               else 'Сбросить прогресс?', 12, o+143, 216, 28)
        center('Прогресс сохранится' if confirma == 'trocar'
               else 'У этого друга новое яйцо', 12, o+171, 216, 20, ACC)
        button('Да', 19, 199, 98, 29, True)
        button('Отмена', 124, 199, 97, 29)
    else:
        label('Время', 13, o+132)
        button('Обычное', 12, 151, 103, 27, hora_modo == 'real')
        button('Быстрое', 125, 151, 103, 27, hora_modo == 'sim')
        if hora_modo == 'sim':
            for i, speed in enumerate((1, 2, 3)):
                button('%dx' % speed, 18 + i*74, 185, 66, 23, vel == speed)
        else:
            center('Сейчас ' + relogio, 14, o+183, 212, 24)
        button('Звук' if som_ligado else 'Тихо', 10, 213, 67, 23, som_ligado)
        button('Wi-Fi', 86, 213, 67, 23)
        button('Сброс', 162, 213, 68, 23)

    # One action per destination: Game in header, Home in footer.
    button('Домой', 50, 241, 140, 29, held=pressed == ('home', None))
    if borda < H:
        hl(0, borda, W, (24, 18, 26))


def _menu_es3_toque(x, y, hora_modo, confirma=None):
    """Fixed-layout ES3C28P touch mapping; all coordinates are local."""
    if not (0 <= x < W and 0 <= y < MENU_FUNDO):
        return None
    if 4 <= y < 31 and 153 <= x < 231:
        return ('fechar', None)
    if 241 <= y < 271 and 50 <= x < 190:
        return ('home', None)
    if 47 <= y < 76:
        for i, (mid, _) in enumerate(MODOS):
            if 12+i*73 <= x < 80+i*73:
                return ('modo', mid)
    if 96 <= y < 130:
        if 12 <= x < 55:
            return ('personagem', -1)
        if 59 <= x < 182:
            return ('cartao', None)
        if 186 <= x < 229:
            return ('personagem', 1)
    if confirma:
        if 199 <= y < 229:
            if 19 <= x < 118:
                return ('sim', None)
            if 124 <= x < 222:
                return ('nao', None)
        return None
    if 151 <= y < 179:
        if 12 <= x < 116:
            return ('hora', 'real')
        if 125 <= x < 229:
            return ('hora', 'sim')
    if hora_modo == 'sim' and 185 <= y < 209:
        for i in range(3):
            if 18+i*74 <= x < 84+i*74:
                return ('vel', i+1)
    if 213 <= y < 237:
        if 10 <= x < 78:
            return ('som', None)
        if 86 <= x < 154:
            return ('wifi', None)
        if 162 <= x < 231:
            return ('zerar', None)
    return None


def menu(borda, modo, id, hora_modo, vel, relogio, som_ligado, pendente=None, confirma=None,
         legenda='', fase='adulto', wifi=1, clock_write=True, menu_text=None,
         home_enabled=False, pressed=None):
    """Painel de ajustes com a borda de baixo em y = borda (0 a 272).
    pendente = personagem escolhido nas setas e ainda nao confirmado;
    confirma = 'trocar' ou 'zerar' mostra a acao no lugar da hora;
    wifi = barrinhas do canto (tocar nelas abre o Wi-Fi): 0 sem rede, 1 configurada, 2 internet ok.
    menu_text draws native settings labels on every animation frame when set.
    It receives logical coordinates, RGB565, and an optional alignment box.
    """
    if home_enabled:
        return _menu_es3(borda, modo, id, hora_modo, vel, relogio, som_ligado,
                         pendente, confirma, legenda, wifi, menu_text, pressed)
    escrever, central, segmento = texto, centro, _seg
    if menu_text is not None:
        def escrever(s, x, y, c, esc=1):
            if not menu_text(s, ri(x), ri(y), C(c), esc):
                texto(s, x, y, c, esc)

        def central(s, y, c, esc=1):
            x = (W - len(s) * 8 * esc) / 2
            if not menu_text(s, ri(x), ri(y), C(c), esc, (0, y, W, 0)):
                texto(s, x, y, c, esc)

        def segmento(x, y, w, h, rot, ligado, fundo=TRAY_BTN):
            rrect(x, y, w, h, 6, ACC if ligado else fundo)
            color = INK if ligado else CREME
            lx, ly = x + ri((w - len(rot) * 8) / 2), y + ri((h - 8) / 2)
            if not menu_text(rot, lx, ly, C(color), 1, (x, y, w, h)):
                texto(rot, lx, ly, color)

    o = borda - MENU_FUNDO                     # tudo desce junto com o painel
    rect(0, o, W, MENU_FUNDO - 10, TRAY)
    rrect(0, o + MENU_FUNDO - 22, W, 22, 10, TRAY)
    central('Настройки', o + 9, BRANCO, 2)
    onda = CREME if som_ligado else MUTEDM
    rect(196, o + 13, 3, 5, CREME); poly(198, o + 15, (0, -1, 6, -5, 6, 8, 0, 4), CREME)
    rect(206, o + 13, 1, 5, onda); rect(209, o + 11, 1, 9, onda)
    if not som_ligado:
        linha(194, o + 22, 211, o + 9, VERMELHO)
    for i in range(3):
        rect(36 + i * 4, o + 19 - i * 3, 3, 3 + i * 3, CREME if i < (0, 2, 3)[wifi] else MUTEDM)
    escrever('Режим', 20, o + 29, CREME)
    for i, (mid, rot) in enumerate(MODOS):
        segmento(MENU_MODE_X + i * MENU_MODE_STEP, o + MENU_MODE_Y,
                 MENU_MODE_W, MENU_MODE_H, rot, modo == mid)
    escrever('Питомец', 16, o + 76, CREME)
    segmento(116, o + 73, 108, 14, 'Сменить друга', bool(pendente))
    mostra = pendente or id
    n = len(ELENCO)
    idx = ELENCO.index(mostra) if mostra in ELENCO else 0
    for k, x in ((-1, 56), (1, 184)):
        personagem(ELENCO[(idx + k) % n], x, o + 142, contorno=False, s=0.3, cru=True)
    rrect(83, o + 87, 74, 64, 9, ACC); rrect(85, o + 89, 70, 60, 8, TRAY_BTN)
    if not pendente and fase == 'ovo':
        ovo(120, o + 146, contorno=False, grama=TRAY, s=0.75)
    elif pendente or fase != 'estrela':
        personagem(mostra, 120, o + 144, 'normal' if mostra in ('gato', 'ryska', 'fennec', 'pato') else 'feliz', contorno=False,
                   s=0.4 if mostra in ('pato', 'calopsita') else 0.45, cru=True)
    poly(14, o + 119, (0, 0, 8, -7, 8, 7), CREME); poly(226, o + 119, (0, 0, -8, -7, -8, 7), CREME)
    if pendente:
        central(NOMES[pendente] + '?', o + 156, ACC)
    else:
        central(legenda or NOMES[id], o + 156, CREME)
    if confirma:
        rrect(16, o + 168, 208, 74, 8, TRAY_BTN)
        if confirma == 'trocar':
            central('Сменить друга?', o + 176, CREME)
            central('Прогресс сохранится', o + 190, ACC)
            confirm_label = 'Сменить'
        else:
            central('Сбросить прогресс?', o + 176, CREME)
            central('Этот друг начнёт с яйца', o + 190, ACC)
            confirm_label = 'Сбросить'
        segmento(24, o + 206, 92, 28, confirm_label, True)
        segmento(124, o + 206, 92, 28, 'Отмена', False, TRAY)
    else:
        escrever('Время', 20, o + 171, CREME)
        segmento(20, o + 182, 98, 26, 'Обычное', hora_modo == 'real')
        segmento(122, o + 182, 98, 26, 'Быстрое', hora_modo == 'sim')
        if hora_modo == 'sim':
            for i, v in enumerate((1, 2, 3)):
                segmento(20 + i * 68, o + 214, 64, 22, '%dx' % v, vel == v)
            central('сутки за %d мин' % VEL_MIN[vel], o + 244, MUTEDM)
        else:
            if clock_write:
                for i, rot in enumerate(AJUSTES_ROT):
                    segmento(MENU_CLOCK_X + i * MENU_CLOCK_STEP, o + 214, MENU_CLOCK_W, 22, rot, False)
            else:
                central('Часы: только чтение', o + 221, CREME)
            central('Сейчас ' + relogio, o + 240, CREME)
        segmento(16, o + 248, 52, 18, 'Сброс', False)
        segmento(172, o + 248, 52, 18, 'Звук' if som_ligado else 'Тихо', som_ligado)
    if home_enabled:
        segmento(80, o + 248, 80, 18, 'Домой', False)
    else:
        rrect(100, o + 256, 40, 4, 2, CREME)
    if borda < H:
        hl(0, borda, W, (24, 18, 26))


def menu_toque(x, y, hora_modo, confirma=None, clock_write=True, home_enabled=False):
    """Hit boxes in the coordinate system of the fully open settings panel."""
    if home_enabled:
        return _menu_es3_toque(x, y, hora_modo, confirma)
    if not (0 <= x < W and 0 <= y < MENU_FUNDO):
        return None
    if y < 26 and 194 <= x < 224:
        return ('som', None)
    if y < 26 and 16 <= x < 49:
        return ('wifi', None)
    if MENU_MODE_Y <= y < MENU_MODE_Y + MENU_MODE_H:
        i, local_x = divmod(x - MENU_MODE_X, MENU_MODE_STEP)
        if 0 <= i < len(MODOS) and local_x < MENU_MODE_W:
            return ('modo', MODOS[i][0])
    if 73 <= y < 87 and 116 <= x < 224:
        return ('personagem', 1)
    if 88 <= y < 164:
        if x < 82:
            return ('personagem', -1)
        if x > 158:
            return ('personagem', 1)
        return ('cartao', None)
    if home_enabled and 248 <= y < 266 and 80 <= x < 160:
        return ('home', None)
    if not home_enabled and 250 <= y < MENU_FUNDO and 92 <= x < 148:
        return ('fechar', None)
    if confirma:
        if 206 <= y < 234:
            if 24 <= x < 116:
                return ('sim', None)
            if 124 <= x < 216:
                return ('nao', None)
        return None
    if 182 <= y < 208:
        if 20 <= x < 118:
            return ('hora', 'real')
        if 122 <= x < 220:
            return ('hora', 'sim')
    if hora_modo == 'sim' and 214 <= y < 236:
        i, local_x = divmod(x - 20, 68)
        if 0 <= i < 3 and local_x < 64:
            return ('vel', i + 1)
    if clock_write and hora_modo == 'real' and 214 <= y < 236:
        i, local_x = divmod(x - MENU_CLOCK_X, MENU_CLOCK_STEP)
        if 0 <= i < len(AJUSTES_MIN) and local_x < MENU_CLOCK_W:
            return ('ajuste', AJUSTES_MIN[i])
    if 248 <= y < 266:
        if 16 <= x < 68:
            return ('zerar', None)
        if 172 <= x < 224:
            return ('som', None)
    return None


def _volta(x, per):
    return ((x % per) + per) % per


def passeio(ph, off, t, id, pe, moedas, campo, mundo, olhos='feliz', boca='sorriso', auto=0, fase='adulto', motion=None):
    """off = deslocamento do mundo em px; mundo = lista de x das moedas ainda no chao;
    auto = direcao do andar sozinho (a seta desse lado fica laranja)."""
    for i in range(6):
        arvore(_volta(i * 60 - off // 2, W + 60) - 30, GROUND, ph['longe'], 10)
    rect(0, GROUND, W, H - GROUND, ph['grama'])
    x = -_volta(off, 16)
    while x < W:
        rect(x, GROUND + 16, 8, 6, ph['grama_e'])
        x += 16
    rect(0, 240, W, H - 240, ph['grama_e'])
    for i in range(4):
        arvore(_volta(i * 90 - off, W + 80) - 40, GROUND, ph['perto'], 16, True)
    sx = _volta(200 - off, W + 80) - 40
    rect(sx, GROUND - 26, 3, 26, MADEIRA)
    rect(sx - 9, GROUND - 30, 21, 10, MADEIRA_CL); _fb.rect(ri(sx - 9), GROUND - 30, 21, 10, C(OL(MADEIRA_CL)))
    for wx in mundo:
        mx = wx - off
        if -10 < mx < W + 10:
            my = GROUND - 34 - abs(math.sin(t / 300 + wx)) * 4
            ell(mx, my, 4, 4, OL(AMARELO)); ell(mx, my, 3, 3, AMARELO)
    if fase != 'estrela':
        ell(110, FEET + 1, 12 if fase == 'filhote' else 26, 4, ph['grama_e'])
        personagem(id, 110, pe, olhos, boca, fase=fase, grama=ph['grama'], motion=motion)
    etiqueta('Поле %d' % campo, 8, x=30)
    s = 'x%d' % moedas
    size = _medir_texto_jogo(s)
    cy = 16
    if size is not None:
        tw, th = size
        h = th + 6
        cy = 8 + h // 2
        x0 = W - 30 - tw - 26
        rrect(x0, 8, tw + 26, h, 6, TRAY)
        texto_jogo(s, x0 + 20, 11, CREME, 1, (x0 + 20, 8, tw, h))
    else:
        x0 = W - 30 - (len(s) * 8 + 24)
        etiqueta('  ' + s, 8, x=x0)
    ell(x0 + 12, cy, 4, 4, OL(AMARELO)); ell(x0 + 12, cy, 3, 3, AMARELO)
    poly(10, 140, (0, 0, 8, -6, 8, 6), ACC if auto < 0 else CREME)
    poly(230, 140, (0, 0, -8, -6, -8, 6), ACC if auto > 0 else CREME)
