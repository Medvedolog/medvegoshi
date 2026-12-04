"""ES3C28P native Pip has a separate, timeless introduction (host only)."""
import ast
from pathlib import Path
import unittest
from ports import es3c28p_pip_entry as entry
from ports import package_es3c28p_app as package


ROOT = Path(__file__).resolve().parents[1]
MAIN = ROOT / "main.py"


def main_function(name):
    tree = ast.parse(MAIN.read_text(encoding="utf-8"))
    return next(node for node in tree.body
                if isinstance(node, ast.FunctionDef) and node.name == name)


class NativePipEntryTests(unittest.TestCase):
    def test_arrival_distinct_from_egg_and_ends_on_exact_resting_pose(self):
        self.assertIn("ports/es3c28p_pip_entry.py", [p for p, _ in package.APP_FILES])
        begin = entry.pose(0)
        jump = entry.pose(500)
        middle = entry.pose(1000)
        done = entry.pose(entry.DURATION_MS)
        self.assertEqual(begin[2], "fechados")
        self.assertLess(begin[1], 1)
        self.assertLess(jump[0], 0)
        self.assertEqual(middle[2], "feliz")
        self.assertEqual(done, (0, 1.0, "normal", "sorriso"))
        self.assertEqual(entry.pose(99999), done)
        self.assertEqual(entry.pose(-500), begin)

    def test_native_pip_lifecycle_is_visual_and_does_not_change_save(self):
        funcs = [main_function("fase_vida"), main_function("envelhecer"),
                 main_function("recuperar_tempo_desligado")]
        original = {"idade_min": 0.0, "morto": False,
                    "fome": 80, "epoch": 0}
        pet = dict(original)
        env = {
            "runtime_profile_id": "ips-28-es3c28p",
            "pip_life_nonstandard": lambda: True,
            "pet": pet, "DIA_MIN": 1440, "DIAS_OVO": 1,
            "DIAS_FILHOTE": 3,
        }
        exec(compile(ast.Module(body=funcs, type_ignores=[]),
                     str(MAIN), "exec"), env)
        self.assertEqual(env["fase_vida"](), "adulto")
        self.assertIsNone(env["envelhecer"](600000))
        self.assertIsNone(env["recuperar_tempo_desligado"]())
        self.assertEqual(pet, original)
        # Disabling native opt-in reveals the original egg. It was never
        # converted, reset, hatched or overwritten by the presentation mode.
        env["pip_life_nonstandard"] = lambda: False
        self.assertEqual(env["fase_vida"](), "ovo")

    def test_native_pip_visual_state_not_conditioned_on_real_time_mode(self):
        tree = ast.parse(MAIN.read_text(encoding="utf-8"))
        fn = next(node for node in tree.body if isinstance(node, ast.FunctionDef)
                  and node.name == "pip_life_nonstandard")
        env = {
            "runtime_profile_id": "ips-28-es3c28p",
            "cfg": {"personagem": "pip", "pip_native": True,
                    "modo": "explore", "hora": "sim"},
        }
        exec(compile(ast.Module(body=[fn], type_ignores=[]),
                     str(MAIN), "exec"), env)
        self.assertTrue(env["pip_life_nonstandard"]())
        env["cfg"]["pip_native"] = False
        self.assertFalse(env["pip_life_nonstandard"]())
        env["cfg"]["pip_native"] = True
        env["cfg"]["personagem"] = "capi"
        self.assertFalse(env["pip_life_nonstandard"]())
        env["cfg"]["personagem"] = "pip"
        env["runtime_profile_id"] = "amoled-v1"
        self.assertFalse(env["pip_life_nonstandard"]())

    def test_arrival_uses_native_pip_mood_not_egg(self):
        fn = main_function("desenhar_pip_entrada")
        calls = []
        class Graphics:
            FEET = 205
            STAT = {"alegria": (50, 100, 150)}
            def sombra(self,*args): calls.append(("sombra", args))
            def personagem(self,*args,**kw):
                calls.append(("pet",args,kw))
                return (165,100,30)
            def coracao(self,*args): calls.append(("heart",args))
            def fala(self,*args): calls.append(("say",args))
            def hud_pet(self,*args): calls.append(("hud",args))
        class Clock:
            @staticmethod
            def ticks_diff(a,b): return a-b
        env = {
            "time":Clock, "anim_ini":100, "speech_dismissed_intro_time":None,
            "L":{"x":120}, "d":Graphics(),
            "pet":{"fome":80},
        }
        exec(compile(ast.Module(body=[fn], type_ignores=[]),
                     str(MAIN), "exec"),env)
        env["desenhar_pip_entrada"](700,{})
        pets=[x for x in calls if x[0]=="pet"]
        self.assertEqual(len(pets),1)
        self.assertEqual(pets[0][1][0],"pip")
        self.assertEqual(pets[0][2]["fase"],"adulto")
        self.assertEqual(pets[0][2]["pip_state"][0],"happy")
        self.assertNotIn("ovo", [x[0] for x in calls])
        self.assertIn("say", [x[0] for x in calls])

    def test_launch_is_explicit_only_for_native_pip_care_selection(self):
        source=(ROOT/"ports"/"es3c28p_launch.py").read_text(encoding="utf-8")
        self.assertIn('game.pip_intro_pending = True',source)
        game_source = MAIN.read_text(encoding="utf-8")
        self.assertIn("if globals().get('pip_intro_pending', False):",game_source)
        self.assertIn("iniciar_anim('pip_entrada')",game_source)
        self.assertIn("pip_som('happy', 'feliz')",game_source)
        self.assertIn('game.cfg.get("pip_native") is True',source)
        self.assertIn('pet == "pip"',source)


if __name__ == "__main__":
    unittest.main()
