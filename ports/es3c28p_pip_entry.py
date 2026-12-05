"""ES3C28P native Pip's independent arrival (no Capigoshi egg sequence).

The original C module owns the eye raster and the native pet state;
this bounded 1.6 second animation merely positions its Zoo body on screen.
Does not allocate frame buffers or modify native Pip save data.
"""
DURATION_MS = 1600


def pose(elapsed_ms):
    """Return feet offset, size, eyes, mouth for Pip's greeting animation."""
    t = max(0, min(DURATION_MS, int(elapsed_ms)))
    if t < 300:
        u = t / 300.0
        # The little creature uncurls, eyes shut.
        return (int(12 - 12*u), 0.70 + 0.3*u,
                "fechados" if t < 210 else "susto", "o")
    if t < 800:
        u = (t - 300) / 500.0
        # Springy leap and excited pupils, with fixed feet anchor.
        return (-int(23 * 4*u*(1-u)), 1.0 + 0.07 * (1-u),
                "feliz", "aberta")
    if t < 1190:
        u = (t - 800) / 390.0
        return (-int(7 * 4*u*(1-u)), 1.0, "feliz", "sorriso")
    if t < 1410:
        return (0, 1.0, "fechados", "sorriso")
    return (0, 1.0, "normal", "sorriso")
