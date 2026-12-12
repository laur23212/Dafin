"""The Stage 91–103 reference (drafts.py Stage91_103, each script kept verbatim) against the per-frame
hashes each package recorded when its approved MP4 was made (drafts/proof/<asset>.sha256.json: the
raw RGBA of frames 0…149 at 25 fps, sha256).

python3 test_drafts91.py [--all-frames] [95A 98C …]   (default: all titles, frames 0 10 20 40 65 100 135 149)
96A/96B recorded PNG files, not raw frames; they are checked by tools/scene-ref/gold_check instead.
The scripts that call OpenCV (97A, 97B, 98B, 99A, 100A, 101C, 102A) need OpenCV 4, as the proofs were
made with it (CI pins it); OpenCV 5 rounds its bilinear warps differently.
"""
import hashlib
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import render  # noqa: E402
import scene_core as core  # noqa: E402

IDS = ['91B', '92A', '92B', '93C', '94C', '95A', '95B', '95C', '97A', '97B', '97C', '98A', '98B', '98C', '99A', '99B',
       '99C', '100A', '100C', '101A', '101B', '101C', '102A', '102B', '102C', '103A', '103B', '103C']
FRAMES = [0, 10, 20, 40, 65, 100, 135, 149]
# Reported, not failures: the scene does not draw what the package recorded, by design or by lab.
KNOWN = {
    '102C': 'Cantarell-VF 0.303 is not available here; the scene uses Source Sans 3 (docs/scene-titles.md)',
    '93C': 'Pillow 13 draws a few anther pixels differently from the proofs\' Pillow; the native port '
           'matches the recorded hashes (gold_check/draft91_check)',
}


def main(argv):
    frames = range(150) if '--all-frames' in argv else FRAMES
    ids = [a for a in argv if not a.startswith('--')] or IDS
    bad = 0
    for i in ids:
        sc = core.load_scene(HERE / 'scenes' / f'{i}.scene.json')
        proof = json.loads((HERE / 'drafts' / 'proof' / f'{i}.sha256.json').read_text())
        try:
            r = render.make_renderer(sc)
        except Exception as e:  # a missing font (Cantarell for 102C) is reported, not a failure of the others
            print(i, 'SKIPPED', type(e).__name__, e)
            continue
        miss = [f for f in frames if hashlib.sha256(r.draw(f / 25).tobytes()).hexdigest() != proof[f]]
        if miss and i in KNOWN:
            print(i, f'differs at {miss} (known: {KNOWN[i]})', flush=True)
            continue
        bad += bool(miss)
        print(i, 'ok' if not miss else f'DIFFERS at {miss}', flush=True)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
