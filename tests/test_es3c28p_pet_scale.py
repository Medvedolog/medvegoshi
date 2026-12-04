"""ES3C28P game pet size is 1.5x; menu previews and AMOLED stay stable."""
import ast
import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "desenho.py"


class ScaleTests(unittest.TestCase):
    def test_port_only_pet_scale(self):
        source = ast.parse(SCRIPT.read_text(encoding="utf-8"))
        names = {"usar_escala_porta", "personagem"}
        functions = [n for n in source.body if isinstance(n, ast.FunctionDef)
                     and n.name in names]
        self.assertEqual(len(functions), 2)
        observed = []
        class Sprites:
            def draw(self, *args, **kwargs): return None
        def artist(cx, pe, eyes, mouth, sick, scale, outline):
            observed.append(scale)
            return pe, pe-100*scale, 35*scale, []
        env = {
            "__name__": "es3_scale_test",
            "_port_pet_scale": 1.0, "CHAR_SCALE": 0.74, "_T": None,
            "_fb": object(), "W": 240, "H": 284,
            "ELENCO": ("capi",), "zoo_sprites": Sprites(), "zoo_registry": object(),
            "olhos_ult": [], "_FUNCS": {"capi": artist}, "OL": lambda x: x,
            "_animal_plugin": None, "ovo": lambda *args, **kwargs: kwargs.get("s", 1.0),
        }
        exec(compile(ast.Module(body=functions, type_ignores=[]), str(SCRIPT), "exec"), env)
        f = env["personagem"]
        f("capi", 110, 205)
        self.assertAlmostEqual(observed[-1], 0.74)
        env["usar_escala_porta"](1.5)
        f("capi", 110, 205)
        self.assertAlmostEqual(observed[-1], 0.74 * 1.5)
        f("capi", 110, 205, cru=True, s=0.3)
        self.assertAlmostEqual(observed[-1], 0.3)
        self.assertEqual(f("capi", 110, 205, fase="ovo"), 1.5)
        with self.assertRaises(ValueError):
            env["usar_escala_porta"](2.0)


if __name__ == "__main__":
    unittest.main()
