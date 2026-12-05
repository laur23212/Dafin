"""The Stage 77–88 scenes, drawn by the reference (drafts.py: each package's script, verbatim),
against the per-frame hashes the packages recorded when the approved MP4s were made
(drafts/proof/). Run from tools/scene-ref:  python3 test_drafts77.py [step=5] [77A 82B …]

Expected differences, reported but not failures:
  78B, 80B  cv2.remap: the proofs were made with OpenCV 4.13; another major version rounds a few
            edge pixels by 1–2 levels.
  87B, 87C  the subtitle's Noto Sans is a newer build than the proofs' Debian 2.004 (scene-fonts/
            noto-sans): from frame 30 on, a few anti-aliased subtitle pixels differ (≤ 9 levels).
  86B       needs cairosvg (skipped without it).
  86A       left out of this test and of the app (scenes-pending/): it needs the Kogaion SC FR font,
            whose licence is personal use only and forbids redistribution, so neither the repo nor CI
            can have it. Re-add '86A' to IDS to check it on a machine that has the font.
Scenes without native drawing yet wait in scenes-pending/ (not bundled into the app).
"""
import hashlib
import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import render  # noqa: E402
import scene_core as core  # noqa: E402

PROOF = HERE / 'drafts' / 'proof'
IDS = ['77A', '78A', '78B', '78C', '80A', '80B', '80C', '80D', '81A', '81B', '81C', '82A', '82B', '82C', '82D',
       '83A', '83B', '83C', '84A', '84B', '84C', '84D', '86B', '87A', '87B', '87C', '88C']


def proof(aid):
    for suffix, kind in (('.sha256.txt', 'rgba'), ('.sha256.json', 'rgba'), ('.alpha-md5.txt', 'md5')):
        p = PROOF / (aid + suffix)
        if p.exists():
            hs = json.loads(p.read_text()) if suffix.endswith('json') else p.read_text().split()
            return hs, ('local' if aid.startswith('83') else kind)


def digest(im, kind):
    a = np.asarray(im.convert('RGBA'))
    if kind == 'md5':  # FFmpeg framemd5 of the decoded BGRA alpha video (82A–D)
        return hashlib.md5(a[..., [2, 1, 0, 3]].tobytes()).hexdigest()
    if kind == 'local':  # 83A–C hashed their 1600×800 canvas, placed at (160, 140)
        a = np.ascontiguousarray(a[140:940, 160:1760])
    return hashlib.sha256(a.tobytes()).hexdigest()


def expected_difference(aid):
    if aid in ('78B', '80B'):
        import cv2
        return not cv2.__version__.startswith('4.')
    return aid in ('87B', '87C')


def main():
    args = sys.argv[1:]
    step = int(args.pop(0)[5:]) if args and args[0].startswith('step=') else 5
    ids = args or IDS
    failed = []
    for aid in ids:
        p = HERE / 'scenes' / f'{aid}.scene.json'
        sc = core.load_scene(p if p.exists() else HERE / 'scenes-pending' / f'{aid}.scene.json')
        try:
            r = render.make_renderer(sc)
        except ImportError as e:
            print(f'{aid}: skipped ({e.name} not installed)')
            continue
        hs, kind = proof(aid)
        fps = sc.raw['timing']['fps']
        bad = [i for i in range(0, len(hs), step) if digest(r.draw(i / fps), kind) != hs[i]]
        n = len(range(0, len(hs), step))
        note = ''
        if bad and expected_difference(aid):
            note = ' (expected, see the docstring)'
        elif bad:
            failed.append(aid)
        print(f'{aid}: {n - len(bad)}/{n} frames identical to the proof{note}', flush=True)
    if failed:
        print('FAILED:', ' '.join(failed))
        sys.exit(1)


if __name__ == '__main__':
    main()
