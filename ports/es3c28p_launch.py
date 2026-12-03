"""Explicit ES3C28P REPL launcher. Never installed as main.py."""
import sys
from ports import runtime_handoff

APP_NAME = "es3_game_app"

def run(*, enabled=False, audio=False):
    if enabled is not True or type(audio) is not bool:
        raise RuntimeError("Explicit ES3C28P enable required")
    if APP_NAME in sys.modules:
        raise RuntimeError("Reset before launching again")
    import os
    os.stat(APP_NAME + ".py")
    import pip_native
    from ports.v1_bundle_guard import verify_files, REQUIRED_PIP
    if getattr(pip_native, "ABI_VERSION", None) != 1 or not all(
            callable(getattr(pip_native, method, None)) for method in REQUIRED_PIP):
        raise RuntimeError("Native Pip API mismatch")
    verify_files(getattr(pip_native, "APP_INDEX_SHA256", None),
                 required_entry=APP_NAME + ".py")
    from ports.es3c28p import create_profile
    audio_factory = None
    if audio:
        from ports.es3c28p_audio import make_audio
        audio_factory = make_audio
    profile = create_profile(enabled=True, audio_factory=audio_factory)
    try:
        runtime_handoff.stage(profile, False)  # no radio or NTP on the test stand
        try:
            game = __import__(APP_NAME)
        finally:
            runtime_handoff.clear()
        if getattr(game, "runtime_profile_id", None) != "ips-28-es3c28p":
            raise RuntimeError("Wrong game runtime profile")
        return game.principal()
    finally:
        profile.close()
