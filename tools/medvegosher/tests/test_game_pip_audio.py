"""Regression tests for on-device ES3C28P pet rendering, native Pip and audio."""
import ast
from pathlib import Path
import sys
import types
import unittest
from unittest.mock import patch

from ports import es3c28p_launch
from ports import es3c28p_audio


ROOT = Path(__file__).resolve().parents[3]


class NativePipLaunchTests(unittest.TestCase):
    def _launch(self, enabled):
        native = types.ModuleType("pip_native")
        native.APP_INDEX_SHA256 = "a" * 64
        guard = types.ModuleType("ports.v1_bundle_guard")
        guard.verify_files = lambda digest, required_entry: None
        game = types.ModuleType("es3_game_app")
        game.runtime_profile_id = "ips-28-es3c28p"
        game.cfg = {"personagem": "pip", "pip_native": False, "hora": "sim",
                    "som": False, "modo": "companion", "casa": "companion"}
        game.salvar = lambda name, data: True
        game.principal = lambda: dict(game.cfg)
        profile = types.SimpleNamespace(
            profile_id="ips-28-es3c28p",
            som=types.SimpleNamespace(ligado=True))
        with patch.dict(sys.modules, {"pip_native": native,
                                      "ports.v1_bundle_guard": guard,
                                      "es3_game_app": game}):
            result = es3c28p_launch.run_with_profile(
                profile, mode="pet", pet="pip", pip_native=enabled)
        return result, game

    def test_native_pip_is_true_boolean_not_imported_module(self):
        result, game = self._launch(True)
        self.assertIs(result["pip_native"], True)
        self.assertEqual(result["hora"], "real")
        self.assertTrue(game.pip_intro_pending)
        self.assertIs(result["som"], True)

    def test_native_pip_can_be_disabled(self):
        result, game = self._launch(False)
        self.assertIs(result["pip_native"], False)
        self.assertFalse(hasattr(game, "pip_intro_pending"))


class PetScaleTests(unittest.TestCase):
    def test_es3c28p_pet_scale_is_half_of_previous(self):
        tree = ast.parse((ROOT / "main.py").read_text(encoding="utf-8"))
        values = [node.args[0].value for node in ast.walk(tree)
                  if isinstance(node, ast.Call)
                  and isinstance(node.func, ast.Attribute)
                  and node.func.attr == "usar_escala_porta"]
        self.assertEqual(values, [0.75])

    def test_native_eyes_are_wired_to_normal_game_frame(self):
        game = (ROOT / "main.py").read_text(encoding="utf-8")
        artist = (ROOT / "desenho.py").read_text(encoding="utf-8")
        self.assertIn("pip_state=native_pip_state, motion=motion", game)
        self.assertIn("id == \"pip\" and pip_state is not None", artist)


class DiagnosticWaveformTests(unittest.TestCase):
    def test_diagnostic_tone_is_bounded_and_not_square(self):
        audio = es3c28p_audio.ES3Audio.__new__(es3c28p_audio.ES3Audio)
        audio._mono = bytearray(es3c28p_audio.FRAMES * 2)
        audio._stereo = bytearray(es3c28p_audio.FRAMES * 8)
        audio._tone_total = 12800
        audio._tone_at = 100
        audio._phase = 0
        audio._freq = 880
        audio._kind = es3c28p_audio._TONE
        audio._diagnostic_tone = True
        audio._render()
        frames = [int.from_bytes(audio._stereo[i+2:i+4], "little", signed=True)
                  for i in range(0, audio._end, 8)]
        self.assertGreater(len(set(frames)), 12)
        self.assertTrue(all(abs(v) <= 4096 for v in frames))
        self.assertLess(max(abs(b-a) for a,b in zip(frames, frames[1:])), 1500)
        self.assertEqual(audio._end, es3c28p_audio.FRAMES * 8)


if __name__ == "__main__":
    unittest.main()
