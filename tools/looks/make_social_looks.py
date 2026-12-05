"""Writes Dafin's "Social" looks: colour grades in the spirit of the most used Instagram filters.

Each look is a plain function from sRGB (0..1, numpy arrays) to sRGB, baked into a 33-point .cube
(red fastest, as src/engine/color/CubeLut.cpp reads it) next to a look.json. The Instagram filter
each one is modelled on goes into "tags" only, so searching "clarendon" finds it while the label
stays Dafin's own.

usage: python3 -I tools/looks/make_social_looks.py [looks folder]   (default: ./looks)
Check the result with tools/asset-audit/lut_audit.py.
"""
import json
import os
import sys

import numpy as np

SIZE = 33
LUMA = np.array([0.2126, 0.7152, 0.0722])


def luma(c):
    return (c * LUMA).sum(-1, keepdims=True)


def saturate(c, amount):
    y = luma(c)
    return y + (c - y) * amount


def s_curve(x, strength, pivot=0.5):
    """Contrast around pivot that stays inside 0..1 and keeps black and white where they are."""
    x = np.clip(x, 0.0, 1.0)
    lo = pivot * (x / pivot) ** (1.0 + strength)
    hi = 1.0 - (1.0 - pivot) * ((1.0 - x) / (1.0 - pivot)) ** (1.0 + strength)
    return np.where(x < pivot, lo, hi)


def lift(c, black, white=1.0):
    return black + c * (white - black)


def tone_masks(c):
    y = np.clip(luma(c), 0, 1)
    shadows = (1.0 - y) ** 2
    highlights = y ** 2
    return shadows, highlights


def split_tone(c, shadow_rgb, highlight_rgb, amount=1.0):
    sh, hi = tone_masks(c)
    return c + amount * (sh * np.array(shadow_rgb) + hi * np.array(highlight_rgb))


def hue(c):
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    mx, mn = c.max(-1), c.min(-1)
    d = np.where(mx - mn < 1e-6, 1e-6, mx - mn)
    h = np.where(mx == r, ((g - b) / d) % 6, np.where(mx == g, (b - r) / d + 2, (r - g) / d + 4))
    return (h * 60.0) % 360.0, (mx - mn) / np.maximum(mx, 1e-6)


def hue_band(c, centre, width):
    """0..1 weight for colours near a hue (degrees), faded out for greys."""
    h, s = hue(c)
    dist = np.abs((h - centre + 180.0) % 360.0 - 180.0)
    w = np.clip(1.0 - dist / width, 0.0, 1.0)
    w = w * w * (3 - 2 * w)
    return (w * np.clip(s * 3.0, 0.0, 1.0))[..., None]


def skin(c):
    return hue_band(c, 25.0, 22.0)


# ---- the looks -----------------------------------------------------------------------------------

def crisp_pop(c):  # Clarendon: crisp contrast, cool tones, warm skin kept
    sk = skin(c)
    out = s_curve(c, 0.32)
    cool = split_tone(out, (-0.035, 0.0, 0.05), (-0.02, 0.01, 0.035))
    out = cool * (1 - sk * 0.8) + out * (sk * 0.8)
    out = saturate(out, 1.18)
    return out


def warm_market(c):  # Juno: warm reds and yellows up, shadows a touch cool
    warm = np.maximum(hue_band(c, 5.0, 40.0), hue_band(c, 50.0, 35.0))
    y = luma(c)
    out = c + warm * (c - y) * 0.45
    out = out + warm * np.array([0.02, 0.008, -0.02])
    out = split_tone(out, (-0.02, 0.0, 0.03), (0.015, 0.008, -0.01))
    out = s_curve(out, 0.16)
    return out


def golden_antique(c):  # Valencia: soft sun-kissed gold with a slight antique fade
    out = saturate(c, 0.88)
    out = out * np.array([1.05, 1.0, 0.9]) + np.array([0.02, 0.012, 0.0])
    out = split_tone(out, (0.03, 0.015, -0.01), (0.015, 0.01, -0.015))
    out = lift(s_curve(out, 0.06), 0.06, 0.97)
    return out


def washed_daydream(c):  # Gingham: dreamy, washed out, warm haze
    out = saturate(c, 0.72)
    out = s_curve(out, -0.18)
    out = lift(out, 0.13, 0.95)
    out = out + np.array([0.03, 0.018, -0.005]) * (1 - luma(out))
    return out


def fresh_outdoors(c):  # Lark: brighter, blues and greens up, reds down
    blue = hue_band(c, 210.0, 45.0)
    green = hue_band(c, 110.0, 55.0)
    red = hue_band(c, 0.0, 30.0)
    y = luma(c)
    out = c + (blue + green) * (c - y) * 0.35 - red * (c - y) * 0.25
    out = 1.0 - (1.0 - np.clip(out, 0.0, 1.0)) ** 1.22  # exposure lift that rolls off at white
    out = lift(out, 0.02)
    return out


def natural_warmth(c):  # Oslo: natural warmth, clean contrast
    out = c * np.array([1.035, 1.0, 0.955])
    out = s_curve(out, 0.12)
    out = saturate(out, 1.06)
    return out


def clean_warm_contrast(c):  # Melbourne: warm mids, deeper contrast, clean whites
    out = s_curve(c, 0.24)
    y = luma(out)
    mids = 4.0 * y * (1.0 - y)
    out = out + mids * np.array([0.025, 0.01, -0.02])
    out = split_tone(out, (-0.01, 0.006, 0.02), (0.0, 0.0, 0.0))
    out = saturate(out, 1.04)
    return out


def dramatic_mono(c):  # Tokyo: high-contrast black and white
    # A little red-filter weighting darkens skies and keeps skin bright, as film photographers did.
    y = (c * np.array([0.36, 0.56, 0.08])).sum(-1, keepdims=True)
    y = s_curve(y, 0.55)
    y = np.clip((y - 0.02) / 0.97, 0.0, 1.0)
    return np.repeat(y, 3, -1)


LOOKS = [
    ("social_crisp_pop", "Crisp Pop", crisp_pop, 1400,
     "Crisp contrast and cool colour with skin kept warm. A bright, punchy grade for any post.",
     ["clarendon", "instagram", "cool", "contrast", "punchy"]),
    ("social_warm_market", "Warm Market", warm_market, 1410,
     "Rich reds and yellows with slightly cool shadows. Made for food and street shots.",
     ["juno", "instagram", "food", "street", "warm"]),
    ("social_golden_antique", "Golden Antique", golden_antique, 1420,
     "A soft, sun-kissed golden glow with a gentle antique fade.",
     ["valencia", "instagram", "golden", "sun", "vintage"]),
    ("social_washed_daydream", "Washed Daydream", washed_daydream, 1430,
     "Dreamy and washed out: softer colours, lifted blacks and a warm haze.",
     ["gingham", "instagram", "faded", "dreamy", "vintage"]),
    ("social_fresh_outdoors", "Fresh Outdoors", fresh_outdoors, 1440,
     "Brighter, with richer blues and greens and calmer reds. Made for landscapes and outdoor clips.",
     ["lark", "instagram", "landscape", "nature", "bright"]),
    ("social_natural_warmth", "Natural Warmth", natural_warmth, 1450,
     "Natural warmth with clean contrast, for Stories and Reels that should look real.",
     ["oslo", "instagram", "stories", "reels", "natural"]),
    ("social_clean_warm_contrast", "Clean Warm Contrast", clean_warm_contrast, 1460,
     "Warm midtones, deeper contrast and clean whites, for creator videos.",
     ["melbourne", "instagram", "stories", "reels", "clean"]),
    ("social_dramatic_mono", "Dramatic Mono", dramatic_mono, 1470,
     "High-contrast black and white for dramatic clips.",
     ["tokyo", "instagram", "black and white", "monochrome", "noir"]),
]


def soft_range(x, knee=0.06, lo=0.012, hi=0.989):
    """Roll saturated colours off smoothly instead of clipping them flat, then keep the output in
    the same 0.012..0.989 range as the other bundled looks, so a look never crushes detail to pure
    black or pure white on its own."""
    x = np.where(x > 1.0 - knee, 1.0 - knee + knee * np.tanh((x - (1.0 - knee)) / knee), x)
    x = np.where(x < knee, knee - knee * np.tanh((knee - x) / knee), x)
    return lo + (hi - lo) * np.clip(x, 0.0, 1.0)


def apply(fn, rgb):
    return soft_range(fn(np.asarray(rgb, np.float64)))


def bake(fn):
    g = np.linspace(0.0, 1.0, SIZE)
    b, gg, r = np.meshgrid(g, g, g, indexing="ij")  # red fastest when flattened
    grid = np.stack([r, gg, b], -1).reshape(-1, 3)
    return apply(fn, grid)


def write(root):
    for ident, name, fn, order, description, tags in LOOKS:
        folder = os.path.join(root, ident)
        os.makedirs(folder, exist_ok=True)
        rows = bake(fn)
        with open(os.path.join(folder, "look.cube"), "w", encoding="utf-8", newline="\n") as f:
            f.write(f'TITLE "{name}"\nLUT_3D_SIZE {SIZE}\nDOMAIN_MIN 0.0 0.0 0.0\nDOMAIN_MAX 1.0 1.0 1.0\n')
            for r, g, b in rows:
                f.write(f"{r:.6f} {g:.6f} {b:.6f}\n")
        manifest = {"name": name, "category": "Social", "description": description,
                    "order": order, "tags": tags}
        with open(os.path.join(folder, "look.json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(manifest, f, indent=2, ensure_ascii=False)
            f.write("\n")


if __name__ == "__main__":
    write(sys.argv[1] if len(sys.argv) > 1 else "looks")
