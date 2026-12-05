"""Speech readability and touch-to-dismiss regressions (host only)."""
import ast
from pathlib import Path
from types import SimpleNamespace
import unittest

import vida
from ports import es3c28p_typography as typo, v1_menu_font as noto


ROOT = Path(__file__).resolve().parents[1]


def load_functions(path, names, env):
    tree = ast.parse((ROOT / path).read_text(encoding="utf-8"))
    nodes = [node for node in tree.body
             if isinstance(node, ast.FunctionDef) and node.name in names]
    assert len(nodes) == len(names), (path, names)
    exec(compile(ast.Module(body=nodes, type_ignores=[]),
                 str(ROOT / path), "exec"), env)
    return env


class Surface:
    def __init__(self, background=0):
        self.pixels = {}
        self.background = background

    def fill_rect(self, x, y, w, h, color):
        for py in range(y, y + h):
            for px in range(x, x + w):
                self.pixels[px, py] = color

    def pixel(self, x, y, color=None):
        if color is None:
            return self.pixels.get((x, y), self.background)
        self.pixels[x, y] = color


class SpeechReadabilityTests(unittest.TestCase):
    def test_compact_cyrillic_edges_have_partial_coverage(self):
        fb = Surface(background=0)
        typo._draw_small(fb, "Живой", 12, 12, 0xffff)
        colors = set(fb.pixels.values())
        self.assertIn(0xffff, colors)
        self.assertTrue(any(c not in (0, 0xffff) for c in colors),
                        "compact lettering must not be 1-bit jagged")

    def test_speech_uses_full_size_and_touch_rect_is_precise(self):
        calls = []
        env = {
            "W": 240, "H": 284, "_speech_bounds": None,
            "_port_typography": object(), "_measure_game_text": object(),
            "ri": lambda x: int(x + 0.5),
            "_medir_texto_jogo": lambda s, esc=1: (
                (noto.measure(s, 1), noto.height(1)) if esc == 2
                else (typo._small_width(s), typo.SMALL_H)),
            "rrect": lambda *a: calls.append(("shape", a)),
            "poly": lambda *a: None,
            "texto_jogo": lambda *a: calls.append(("text", a)),
            "texto": lambda *a: calls.append(("fallback", a)),
            "BOL_OL": 1, "CREME": 2, "TEXTO": 3,
        }
        load_functions("desenho.py",
                       ("iniciar_frame_baloes", "balao_toque", "fala"), env)
        env["iniciar_frame_baloes"]()
        env["fala"]("Привет!|Я Пип!", 120, 132)
        self.assertEqual([x[1][4] for x in calls if x[0] == "text"], [2, 2])
        self.assertFalse(any(x[0] == "fallback" for x in calls))
        x0, y0, x1, y1 = env["_speech_bounds"]
        self.assertTrue(0 <= x0 < x1 <= 240 and 0 <= y0 < y1 <= 284)
        self.assertTrue(env["balao_toque"]((x0 + x1) // 2, (y0 + y1) // 2))
        self.assertFalse(env["balao_toque"](230, 260))
        env["iniciar_frame_baloes"]()
        self.assertFalse(env["balao_toque"]((x0 + x1) // 2, (y0 + y1) // 2))

    def test_autonomous_pet_bubble_is_readable_for_five_seconds(self):
        state = vida.nova("capi", 0)
        vida.falar(state, 1000, "Привет!|Как дела?")
        self.assertGreaterEqual(state["bubble"][3] - 1000, 5200)
        vida.falar(state, 1000, "Ура!", "shout")
        self.assertEqual(state["bubble"][3] - 1000, 2600)


class SpeechDismissalTests(unittest.TestCase):
    def setUp(self):
        self.reset = []
        d = SimpleNamespace(
            balao_toque=lambda x, y: 10 <= x < 60 and 20 <= y < 70,
            iniciar_frame_baloes=lambda: self.reset.append(True),
            ELENCO=("pip", "capi"),
        )
        self.env = {
            "d": d,
            "L": {"bubble": ("say", "Привет!", 100, 5500)},
            "baloes": {"p": ["fala", "Привет!", 5500]},
            "vida_out": {"say": "Привет!", "shout": None},
            "cfg": {"modo": "pet"},
            "visita": "", "visita_ini": 100, "VIZ_TURNO": 4500,
            "anim": "", "anim_ini": 100,
            "speech_dismissed_visit": None,
            "speech_dismissed_intro_time": None,
            "time": SimpleNamespace(ticks_diff=lambda a, b: a - b),
            "conversa": lambda: (("p", "Привет!"), ("v", "Привет!")),
        }
        load_functions("main.py", ("dispensar_fala",), self.env)

    def test_outside_tap_is_not_consumed(self):
        self.assertFalse(self.env["dispensar_fala"](90, 90, 400))
        self.assertIn("p", self.env["baloes"])
        self.assertIsNotNone(self.env["L"]["bubble"])
        self.assertFalse(self.reset)

    def test_inside_tap_consumes_only_visible_speech(self):
        self.assertTrue(self.env["dispensar_fala"](20, 40, 400))
        self.assertNotIn("p", self.env["baloes"])
        self.assertIsNone(self.env["L"]["bubble"])
        self.assertIsNone(self.env["vida_out"]["say"])
        self.assertTrue(self.reset)

    def test_clock_driven_dialogue_and_pip_intro_can_be_dismissed(self):
        self.env["cfg"]["modo"] = "companion"
        self.env["visita"] = "pip"
        self.env["anim"] = "pip_entrada"
        self.env["anim_ini"] = 101
        self.assertTrue(self.env["dispensar_fala"](20, 40, 400))
        self.assertEqual(self.env["speech_dismissed_visit"], (100, 0))
        self.assertEqual(self.env["speech_dismissed_intro_time"], 101)


if __name__ == "__main__":
    unittest.main()
