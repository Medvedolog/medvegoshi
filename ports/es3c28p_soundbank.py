"""ES3C28P curated audio bank. Original MedveGoshi effects, never network-loaded.

The device image stores 16 kHz signed PCM16 stereo RAW samples in /sons.
A capped, C-backed buffer conversion streams stereo16 -> I2S stereo32.
Unbundled samples fall back to the original hw.py multiphase melodies.
"""
SOUND_DIR = "sons"
RAW_NAMES = (
    "amor", "banho", "bocejo", "clique", "comer", "feliz",
    "festa", "moeda", "piu", "remedio", "susto", "triste",
)
MELODIES = {
    "clique": ((1800, 25),),
    "feliz": ((784, 80), (988, 80), (1175, 130)),
    "amor": ((659, 70), (784, 70), (1047, 150)),
    "comer": ((600, 50), (0, 30), (600, 50), (0, 30), (700, 70)),
    "banho": ((900, 40), (1300, 40), (1100, 40), (1500, 60)),
    "remedio": ((523, 90), (659, 90), (784, 160)),
    "susto": ((1400, 60), (900, 60), (500, 140)),
    "bocejo": ((500, 140), (400, 180)),
    "piu": ((2600, 40), (0, 30), (3000, 60)),
    "triste": ((440, 120), (370, 180)),
    "festa": ((523, 60), (659, 60), (784, 60),
              (1047, 80), (1319, 80), (1568, 260)),
    # Previously silently ignored when pets earned a coin.
    "moeda": ((1047, 80), (1568, 120)),
    "pulo": ((860, 115),),
}
# The optional Pixabay fala1..4 RAW files were never redistributed. Use
# the bundled MIT Pip native voice synthesizer for each speech variant.
VOICE_NAMES = ("poke", "oh", "happy", "hm")
MAX_RAW_BYTES = 16000 * 4 * 3  # 3 sec max, 192 KiB; source max 60.8 KiB


def raw_path(name):
    if name not in RAW_NAMES:
        raise ValueError("Unknown bundled PCM effect")
    return SOUND_DIR + "/" + name + ".raw"
