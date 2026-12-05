"""Render a bundled effect offscreen, without building Dafin, to see what it does.

Compiles the package's shader with the machine's real GLSL compiler (Mesa through EGL, so it runs
headless, in CI or a cloud shell) and draws it on the drawn test face from effectthumbs, with that
face's exact anchors. A sheet shows, per row: the source, the effect at two moments (for animated
ones), and the same face tilted on a wide frame, which catches mistakes with rotation and aspect.
It also checks that a face effect leaves the frame alone when no face is tracked.

    python3 -I tools/face-effects/check_effect.py face_crying --out sheet.png
    python3 -I tools/face-effects/check_effect.py face_mustache --set style=3 --out goatee.png
    python3 -I tools/face-effects/check_effect.py --thumbnail face_crying face_heart_eyes

--thumbnail writes the package's 256 px thumbnail.webp with the showcase settings below.
Needs numpy, Pillow and libEGL/libGL (Mesa). Nothing here is used by the app.
"""
import argparse
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import drawn_face  # noqa: E402
import glrender  # noqa: E402

EFFECTS = os.path.normpath(os.path.join(HERE, "..", "..", "effects"))

# Settings and moment (seconds) each thumbnail is drawn with: strong enough to read at card size.
THUMBNAILS = {
    "face_big_mouth": ({"size": 2.4, "reach": 2.6, "eyes": 0.3}, 0.1),
    "face_crying": ({}, 0.3),
    "face_cutout": ({"featureSize": 1.8}, 0.0),
    "face_long_nose": ({"stretch": 2.0, "angle": 35}, 0.0),
    "face_mustache": ({"style": 0}, 0.0),
    "face_anime_eyes": ({}, 0.0),
    # The drawn mouth is a thin arc, so the tracked-lip outline would paint a ring round it.
    "face_makeup": ({"u_faceHasContours": 0.0, "lipstick": 0.9, "eyeshadow": 0.8}, 0.0),
    "face_mewing": ({"jaw": 1.2, "smolder": 0.5}, 0.0),
    "face_tiny_face": ({"shrink": 0.5}, 0.0),
    "face_jelly": ({"amount": 0.9}, 0.3),
    "face_heart_eyes": ({}, 0.2),
    "retro_digicam": ({}, 0.0),
    "camera_flash": ({}, 0.3),
}


def load(ident):
    folder = os.path.join(EFFECTS, ident)
    manifest = json.load(open(os.path.join(folder, "effect.json"), encoding="utf-8"))
    passes = manifest["pipeline"]["passes"]
    if len(passes) != 1:
        sys.exit(f"{ident}: only single-pass effects are supported here")
    frag = open(os.path.join(folder, passes[0]["fragmentShader"]), encoding="utf-8").read()
    return manifest, frag


def defaults(manifest, overrides):
    u = {}
    for p in manifest.get("parameters", []):
        key, v = p["identifier"], p.get("defaultValue", 0)
        if key == "faceIndex":
            continue
        if p["type"] == "color":
            v = tuple(int(v[i:i + 2], 16) / 255.0 for i in (1, 3, 5))
        u[key] = float(v) if not isinstance(v, tuple) else v
    u.update(overrides)
    return u


def label(img, text):
    im = Image.fromarray(img)
    ImageDraw.Draw(im).text((3, 3), text, fill=(255, 0, 255))
    return np.array(im)


def sheet(ident, overrides, times):
    manifest, frag = load(ident)
    params = defaults(manifest, overrides)
    straight, u = drawn_face.face_base(256)
    if manifest.get("requires") == "face":
        bare = glrender.render(frag, straight, dict(u, u_faceValid=0.0, **params))
        if np.abs(bare.astype(int) - straight).max() > 1:
            sys.exit(f"{ident}: changes the frame when no face is tracked")
    row = [label(straight, "source")]
    for t in times:
        row.append(label(glrender.render(frag, straight, dict(u, u_time=t, **params)), f"t={t}s"))
    tilted, ut = drawn_face.face_base(256, 22, 1.5)
    row.append(label(glrender.render(frag, tilted, dict(ut, u_time=times[0], **params)), "tilted, wide"))
    return np.hstack(row)


def thumbnail(ident):
    manifest, frag = load(ident)
    overrides, t = THUMBNAILS.get(ident, ({}, 0.0))
    img, u = drawn_face.face_base(256)
    out = glrender.render(frag, img, dict(u, u_time=t, **defaults(manifest, overrides)))
    path = os.path.join(EFFECTS, ident, "thumbnail.webp")
    Image.fromarray(out).save(path, quality=88, method=6)
    print("wrote", os.path.relpath(path, os.path.join(EFFECTS, "..")))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ids", nargs="+")
    ap.add_argument("--set", action="append", default=[], metavar="NAME=VALUE")
    ap.add_argument("--times", default="0,0.37")
    ap.add_argument("--out")
    ap.add_argument("--thumbnail", action="store_true")
    a = ap.parse_args()
    if a.thumbnail:
        for ident in a.ids:
            thumbnail(ident)
        return
    overrides = {k: float(v) for k, v in (s.split("=", 1) for s in a.set)}
    times = [float(t) for t in a.times.split(",")]
    rows = [sheet(ident, overrides, times) for ident in a.ids]
    out = a.out or "effect-check.png"
    Image.fromarray(np.vstack(rows)).save(out)
    print("wrote", out)


if __name__ == "__main__":
    main()
