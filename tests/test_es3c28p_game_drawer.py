"""ES3C28P game drawer: no overlapping touch targets; no sprite redraw."""
import ast
from pathlib import Path
import unittest
from ports import es3c28p as board


ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "desenho.py"


def menu_functions():
    tree = ast.parse(SCRIPT.read_text(encoding="utf-8"))
    keep = ("_menu_es3", "_menu_es3_toque")
    return [n for n in tree.body if isinstance(n, ast.FunctionDef)
            and n.name in keep]


class MenuTests(unittest.TestCase):
    def setUp(self):
        self.labels, self.rects, self.paint = [], [], []
        self.env = {
            "W": 240, "H": 284, "MENU_FUNDO": 272,
            "ri": lambda x: int(x + 0.5), "C": lambda color: color,
            "MODOS": (("pet", "Забота"), ("companion", "Сам"),
                      ("explore", "Гуляшки")),
            "NOMES": {"capi": "Капи", "pip": "Пип"},
            "TRAY": 1, "TRAY_BTN": 2, "ACC": 3, "INK": 4,
            "CREME": 5, "BRANCO": 6,
            "rect": lambda x,y,w,h,c: (self.rects.append(("rect",x,y,w,h)),
                                         self.paint.append(("rect",x,y,w,h,c))),
            "rrect": lambda x,y,w,h,r,c: (self.rects.append(("rrect",x,y,w,h)),
                                           self.paint.append(("rrect",x,y,w,h,c))),
            "hl": lambda *args: None,
            "texto": lambda *args: self.labels.append((args[0],args[1],args[2])),
        }
        exec(compile(ast.Module(body=menu_functions(), type_ignores=[]),
                     str(SCRIPT), "exec"), self.env)

    def draw(self, *, speed="real", confirm=None, mode="pet", pending=None, pressed=None):
        def capture(label,x,y,color,esc=1,box=None):
            self.labels.append((label,x,y))
            return True
        self.env["_menu_es3"](272,mode,"capi",speed,2,"12:01",True,
                               pending if pending is not None else ("pip" if confirm else None),
                               confirm,"",1,capture,pressed)

    def hit(self,x,y,*,mode="real",confirm=None):
        return self.env["_menu_es3_toque"](x,y,mode,confirm)

    def test_drawer_rects_fit_inside_240x272_and_have_explicit_exits(self):
        for mode, confirm in (("real",None), ("sim",None), ("real","trocar"),
                              ("real","zerar")):
            with self.subTest(mode=mode,confirm=confirm):
                self.rects.clear(); self.labels.clear()
                self.draw(speed=mode,confirm=confirm)
                for kind,x,y,w,h in self.rects:
                    self.assertGreaterEqual(x,0)
                    self.assertGreaterEqual(y,0)
                    self.assertLessEqual(x+w,240)
                    self.assertLessEqual(y+h,272)
                labels=[s for s,*_ in self.labels]
                self.assertEqual(labels.count("В игру"),1)
                self.assertEqual(labels.count("Домой"),1)
                self.assertIn("Питомец",labels)
                self.assertNotIn("Настройки\n",labels)

    def test_hit_targets_match_visible_controls(self):
        expected = (
            (180,18,"real",None,("fechar",None)),
            (140,254,"real",None,("home",None)),
            (40,254,"real",None,None),
            (18,60,"real",None,("modo","pet")),
            (212,112,"real",None,("personagem",1)),
            (31,112,"real",None,("personagem",-1)),
            (40,163,"real",None,("hora","real")),
            (171,163,"real",None,("hora","sim")),
            (105,195,"sim",None,("vel",2)),
            (41,224,"real",None,("som",None)),
            (111,224,"real",None,("wifi",None)),
            (192,224,"real",None,("zerar",None)),
            (42,214,"real","trocar",("sim",None)),
            (149,214,"real","trocar",("nao",None)),
            (40,164,"real","trocar",None),
        )
        for x,y,mode,conf,answer in expected:
            with self.subTest(x=x,y=y,mode=mode,confirm=conf):
                self.assertEqual(self.hit(x,y,mode=mode,confirm=conf),answer)
        self.assertIsNone(self.hit(238,273))
        self.assertIsNone(self.hit(210,254))  # footer has no duplicated exit

    def test_persistent_choice_and_transient_press_are_distinct(self):
        self.draw(mode="companion", pending="pip", confirm="trocar",
                  pressed=("modo", "companion"))
        # A pressed mode gets a white outline, with the selected orange inset.
        self.assertIn(("rrect",85,47,68,28,6), self.paint)
        self.assertIn(("rrect",87,49,64,24,3), self.paint)
        # The candidate's name remains visibly selected after touch feedback.
        self.assertIn(("rrect",59,96,122,33,3), self.paint)
        self.assertIn("Пип?", [s for s,*_ in self.labels])
        self.paint.clear(); self.labels.clear()
        self.draw(mode="pet", pressed=("cartao",None))
        self.assertIn(("rrect",59,96,122,33,6), self.paint)
        self.assertIn(("rrect",61,98,118,29,3), self.paint)

    def test_menu_does_not_render_procedural_animals(self):
        menu = next(n for n in menu_functions() if n.name == "_menu_es3")
        calls = [node.func.id for node in ast.walk(menu) if isinstance(node, ast.Call)
                 and isinstance(node.func, ast.Name)]
        self.assertNotIn("personagem",calls)
        self.assertNotIn("ovo",calls)


class Clock:
    def ticks_diff(self,a,b): return a-b


class BackgroundTests(unittest.TestCase):
    def test_freeze_reuses_preallocated_background_and_invalidates_cache(self):
        panel = object.__new__(board.Tela)
        panel.buf = bytearray(b"game")
        panel._background_buf = bytearray(b"land")
        panel._menu_backdrop_active = False
        panel._background_stamp = 44
        panel._menu_idle_key = None
        class Frame:
            def fill(self,v): panel.buf[:] = b"\x00"*4
        panel.fb = Frame()
        panel.draw_game_menu_backdrop(50)
        self.assertEqual(panel._background_buf, bytearray(b"game"))
        panel.buf[:] = b"MENU"
        panel.draw_game_menu_backdrop(100)
        self.assertEqual(panel.buf,bytearray(b"game"))
        panel.draw_game_menu_backdrop(272)
        self.assertEqual(panel.buf,bytearray(b"\x00"*4))
        panel.release_game_menu_backdrop()
        self.assertFalse(panel._menu_backdrop_active)
        self.assertIsNone(panel._background_stamp)

    def test_static_menu_redraw_throttled_but_touch_not_blocked(self):
        panel = object.__new__(board.Tela)
        panel._clock = Clock()
        panel._menu_idle_key = None
        panel._menu_idle_at = 0
        self.assertTrue(panel.game_menu_frame_needed(272,272,False,100,("pet",)))
        self.assertFalse(panel.game_menu_frame_needed(272,272,False,150,("pet",)))
        self.assertTrue(panel.game_menu_frame_needed(272,272,False,200,("pet","change")))
        self.assertTrue(panel.game_menu_frame_needed(272,272,False,1250,("pet","change")))
        self.assertTrue(panel.game_menu_frame_needed(150,272,False,1270,("pet","change")))
        self.assertTrue(panel.game_menu_frame_needed(272,272,True,1280,("pet","change")))


if __name__ == "__main__":
    unittest.main()
