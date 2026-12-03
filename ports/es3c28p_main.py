"""Factory ES3C28P MicroPython entry. Application comes in the same full image.
Hold BOOT during reset for the ROM loader / recovery; never wipes saves.
"""
try:
    from ports.es3c28p_home import run
    run()
except KeyboardInterrupt:
    print("MedveGoshi ES3C28P: REPL recovery")
except Exception as exc:
    import sys
    sys.print_exception(exc)
    print("MedveGoshi: startup failed, USB REPL retained")
