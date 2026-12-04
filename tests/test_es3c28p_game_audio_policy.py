"""ES3C28P game audio policy: explicit toggle, no hidden NTP night mute."""
import ast
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class GameSoundPolicyTests(unittest.TestCase):
    def test_es3c28p_never_silences_for_clock_hour(self):
        tree = ast.parse((ROOT / "main.py").read_text(encoding="utf-8"))
        func = next(n for n in tree.body if isinstance(n, ast.FunctionDef)
                    and n.name == "hora_de_silencio")
        env = {
            "runtime_profile_id": "ips-28-es3c28p",
            "relogio": None, "runtime_clock_write": False,
        }
        exec(compile(ast.Module(body=[func], type_ignores=[]),
                     "main.py", "exec"), env)
        for hour in (0, 7, 12, 21, 22, 23):
            self.assertFalse(env["hora_de_silencio"](), hour)


if __name__ == "__main__":
    unittest.main()
