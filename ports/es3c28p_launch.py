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


def run_with_profile(profile, *, mode=None, pet=None, allow_wifi=True,
                     pip_native=None):
    """Reuse the home menu's live hardware; no second driver instance.
    All pet switching goes through the original transactional Zoo handler.
    """
    import sys
    if profile.profile_id != "ips-28-es3c28p":
        raise RuntimeError("Only ES3C28P home can call this entry")
    if mode is not None and mode not in ("pet", "companion", "explore"):
        raise ValueError("Unknown game mode")
    if pip_native is not None and type(pip_native) is not bool:
        raise ValueError("Pip native choice must be explicit boolean")
    # Re-verify on every transition; selected pet/save data are not in index.
    import pip_native as native_api
    from ports.v1_bundle_guard import verify_files
    verify_files(getattr(native_api,"APP_INDEX_SHA256",None),
                 required_entry=APP_NAME + ".py")
    if APP_NAME in sys.modules:
        game=sys.modules[APP_NAME]
    else:
        runtime_handoff.stage(profile, bool(allow_wifi))
        try:
            game=__import__(APP_NAME)
        finally:
            runtime_handoff.clear()
    if getattr(game,"runtime_profile_id",None)!=profile.profile_id:
        raise RuntimeError("Runtime board changed")
    # Home "Играть" returns to the saved mode. Switching mode and pet is
    # exclusively performed inside the in-game curtain.
    if mode is None:
        mode = game.cfg["modo"]
        if mode not in ("pet", "companion", "explore"):
            raise RuntimeError("Invalid saved game mode")
    if pet is not None and pet != game.cfg["personagem"]:
        game.trocar_pet(pet)
    # Selecting Pip in Zoo is now an explicit opt-in. Native Care runs
    # only in real-time mode with a valid epoch (main.pip_em_uso guards it);
    # never overwrite a native sidecar or auto-enable other pets.
    if game.cfg["personagem"] == "pip" and pip_native is not None:
        game.cfg["pip_native"] = bool(pip_native)
        if pip_native and mode == "pet":
            game.cfg["hora"] = "real"
    game.som = profile.som
    # ES3C28P audio source of truth is the hardware home toggle. Do not
    # revive an old game config where sound was muted on an earlier build.
    # In-game changes are reflected in Home after returning.
    game.cfg["som"] = bool(getattr(profile.som, "ligado", False))
    game.cfg["modo"]=mode
    if mode != "explore":
        game.cfg["casa"]=mode
    if not game.salvar("config.json",game.cfg):
        raise RuntimeError("Cannot save game selection")
    if (mode == "pet" and game.cfg["personagem"] == "pip" and
            game.cfg.get("pip_native") is True and pet == "pip"):
        # Explicit Zoo Pip selection starts its independent animated arrival.
        # Do not overwrite or reset the native C save.
        # Startup Wi-Fi/time sync can take longer than the animation.
        # Start it from principal() only after those operations finish.
        game.pip_intro_pending = True
    try:
        return game.principal()
    except BackToHome:
        return None


class BackToHome(Exception):
    """Explicit touch Home action from shared game settings."""
