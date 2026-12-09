#!/usr/bin/env python3
"""Compare a rendering with the approved reference MP4, frame by frame and actor by actor.

  python3 compare.py --ref original.mp4 --test render.mp4 --scene scene.json --out report/ \
                     [--frames 0,10,20,40,65,90,115,135,149] [--ssim 0.97] [--pos 1.0]

For every frame: whole-frame PSNR and SSIM. For every visible actor, on its region (rest box from
the scene, widened by the motion margin): SSIM, PSNR, the largest channel difference and the
position error (sub-pixel phase correlation of the two regions). Writes report.csv,
summary.json and contact.jpg (reference | test | difference x8). Exit code 1 if a threshold fails.

Scene Title v2 motion (camera, nulls, parenting, motion blur), docs/scene-titles.md "Testing":

  python3 compare.py motion check  [--test-matrices native.json] [--test-frames native_dir/] [--out report/]
  python3 compare.py motion write  (regenerates motion/golden/ from the reference; review the diff)

Scene Title v2 masks and mattes (docs/scene-titles.md, "Masks and mattes (v2)"):

  python3 compare.py masks check  [--test-contract native.json] [--test-frames native_dir/] [--out report/]
  python3 compare.py masks write  (regenerates masks/golden/ from the reference; review the diff)

Tier A: the contract (per golden frame, per sample, per masked actor: every mask's projected and
expanded outline, the plane sums, the matte sums) matches masks/golden/contract.json: outlines to
1e-9 (relative), sums to 1e-7. Tier B: the golden frames, by the same SSIM / shift gate as motion.

Tier A: every matrix (per frame, per sample, per drawn actor: H; per null: Mworld; opacities)
matches motion/golden/matrices.json to 1e-9 (relative, |a-b| <= 1e-9 * max(1, |a|)).
Tier B: the golden frames. A frame where every actor's H is the identity and there is one sample
must be identical; any other frame passes when the SSIM (luma over the BASE matte) of every actor
region (its rest box mapped by each sample's H, plus 20 px) and of the whole visible area is
>= 0.97, and the whole-frame shift is <= 1 px. A shift above 0.25 px is reported as a warning.
"""
from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import render  # noqa: E402
import scene_core as core  # noqa: E402

DEFAULT_FRAMES = [0, 10, 20, 40, 65, 90, 115, 135, 149]


def decode(path, wanted=None):
    cap = cv2.VideoCapture(str(path))
    out, i = {}, 0
    while True:
        ok, f = cap.read()
        if not ok:
            break
        if wanted is None or i in wanted:
            out[i] = f
        i += 1
    cap.release()
    return out, i


def luma(bgr):
    b, g, r = [bgr[:, :, k].astype(np.float64) for k in range(3)]
    return 0.299 * r + 0.587 * g + 0.114 * b


def ssim(a, b):
    """Gaussian SSIM (Wang et al. 2004: 11x11, sigma 1.5) on luma."""
    C1, C2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    x, y = luma(a), luma(b)
    if min(x.shape) < 11:
        return 1.0 if np.array_equal(a, b) else float('nan')
    blur = lambda z: cv2.GaussianBlur(z, (11, 11), 1.5)
    mx, my = blur(x), blur(y)
    sxx, syy, sxy = blur(x * x) - mx * mx, blur(y * y) - my * my, blur(x * y) - mx * my
    m = ((2 * mx * my + C1) * (2 * sxy + C2)) / ((mx * mx + my * my + C1) * (sxx + syy + C2))
    return float(m[5:-5, 5:-5].mean())


def psnr(a, b):
    mse = np.mean((a.astype(np.float64) - b.astype(np.float64)) ** 2)
    return float('inf') if mse == 0 else float(10 * np.log10(255 ** 2 / mse))


def shift(a, b):
    """Sub-pixel (dx, dy) of b relative to a; (0,0) for identical regions."""
    x, y = luma(a).astype(np.float32), luma(b).astype(np.float32)
    if np.array_equal(x, y):
        return 0.0, 0.0
    win = cv2.createHanningWindow((x.shape[1], x.shape[0]), cv2.CV_32F)
    (dx, dy), _ = cv2.phaseCorrelate(x - x.mean(), y - y.mean(), win)
    return float(dx), float(dy)


def actor_regions(sc, t, margin):
    r = render.make_renderer(sc)
    hs, he = core.scene_events(sc)
    boxes = r.rest_boxes((hs + he) / 2)  # every actor at rest in the middle of the hold
    W, H = sc.width, sc.height
    out = {}
    for a in sc.actors:
        if a['id'] not in boxes:
            continue
        ch = core.channels(a, t)
        vis = ch['opacity'] * ch['wipe'] * ch['progress']
        x0, y0, x1, y1 = boxes[a['id']]
        out[a['id']] = (max(0, int(x0) - margin), max(0, int(y0) - margin),
                        min(W, int(np.ceil(x1)) + margin), min(H, int(np.ceil(y1)) + margin), vis)
    return out


MOTION = HERE / 'motion'
REL_TOL = 1e-9
RASTER_SSIM = 0.97
RASTER_SHIFT = 1.0


def _close(a, b):
    if a is None or b is None:
        return a is b
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(_close(a[k], b[k]) for k in a)
    if isinstance(a, list):
        return len(a) == len(b) and all(_close(x, y) for x, y in zip(a, b))
    if isinstance(a, (int, float)):
        return abs(float(a) - float(b)) <= REL_TOL * max(1.0, abs(float(a)))
    return a == b


def _motion_scenes(root=None):
    manifest = json.loads(((root or MOTION) / 'golden' / 'manifest.json').read_text())
    return manifest


def _matte_bgr(rgba):
    base = render.base_matte().astype(np.float64)
    a = rgba[:, :, 3:4].astype(np.float64) / 255.
    rgb = rgba[:, :, :3].astype(np.float64) * a + base * (1 - a)
    return np.uint8(np.clip(np.round(rgb), 0, 255))[:, :, ::-1]


def _visible_box(*ims, margin=20):
    m = np.zeros(ims[0].shape[:2], bool)
    for im in ims:
        m |= im[:, :, 3] > 0
    ys, xs = np.nonzero(m)
    if not len(xs):
        return None
    H, W = m.shape
    return (max(0, xs.min() - margin), max(0, ys.min() - margin), min(W, xs.max() + 1 + margin), min(H, ys.max() + 1 + margin))


def actor_screen_regions(rows, rest, margin=20, size=(1920, 1080)):
    """Per drawn actor: the union over the frame's samples of its rest box mapped by H, plus margin."""
    out = {}
    for row in rows:
        for aid, v in row['actors'].items():
            if v['H'] is None or aid not in rest:
                continue
            H = np.array(v['H']).reshape(3, 3)
            x0, y0, x1, y1 = rest[aid]
            pts = H @ np.array([[x0, x1, x1, x0], [y0, y0, y1, y1], [1, 1, 1, 1]], np.float64)
            xs, ys = pts[0] / pts[2], pts[1] / pts[2]
            b = (xs.min(), ys.min(), xs.max(), ys.max())
            o = out.get(aid, b)
            out[aid] = (min(o[0], b[0]), min(o[1], b[1]), max(o[2], b[2]), max(o[3], b[3]))
    W, H_ = size
    return {k: (max(0, int(np.floor(b[0])) - margin), max(0, int(np.floor(b[1])) - margin),
                min(W, int(np.ceil(b[2])) + margin), min(H_, int(np.ceil(b[3])) + margin)) for k, b in out.items()}


def raster_check(gold, test, exact, regions=None):
    """Tier B for one frame: ok, mode and the measures. Tolerance mode gates the SSIM of every
    actor region (and of the whole visible area) and the whole-frame shift."""
    if exact:
        same = np.array_equal(gold, test)
        return {'ok': bool(same), 'mode': 'exact', 'maxDiff': int(np.abs(gold.astype(int) - test.astype(int)).max())}
    box = _visible_box(gold, test)
    if box is None:
        return {'ok': True, 'mode': 'tolerance', 'ssim': 1.0, 'shift': [0.0, 0.0], 'actors': {}}
    g, t = _matte_bgr(gold), _matte_bgr(test)
    per = {}
    for aid, (x0, y0, x1, y1) in {'_visible': box, **(regions or {})}.items():
        if x1 - x0 >= 11 and y1 - y0 >= 11:
            per[aid] = ssim(g[y0:y1, x0:x1], t[y0:y1, x0:x1])
    sv = min(per.values()) if per else 1.0
    dx, dy = shift(g, t)
    ok = sv >= RASTER_SSIM and abs(dx) <= RASTER_SHIFT and abs(dy) <= RASTER_SHIFT
    warn = max(abs(dx), abs(dy)) > 0.25  # a half-pixel convention error shows here (~0.4 px)
    return {'ok': bool(ok), 'mode': 'tolerance', 'ssim': sv, 'shift': [dx, dy], 'warnShift': bool(warn), 'actors': per}


def _exact_tier(rows):
    return len(rows) == 1 and all(v['H'] is not None and render.motion.is_identity(np.array(v['H']).reshape(3, 3))
                                  for v in rows[0]['actors'].values())


def motion_main(argv, root=None, prog='motion'):
    root = root or MOTION
    ap = argparse.ArgumentParser(prog=f'compare.py {prog}')
    ap.add_argument('action', choices=('check', 'write'))
    ap.add_argument('--test-matrices', help='JSON in the matrices.json layout (from the native mirror)')
    ap.add_argument('--test-frames', help='folder with <scene>/NNNN.png alpha frames (from the native mirror)')
    ap.add_argument('--scene', action='append', help='limit to these scene names')
    ap.add_argument('--out', help='folder for report.json')
    if prog == 'fx':
        ap.add_argument('--test-values', help='JSON in the values.json layout (from the native mirror)')
    o = ap.parse_args(argv)
    gold_dir = root / 'golden'
    manifest = _motion_scenes(root)
    names = [n for n in manifest if not o.scene or n in o.scene]
    if o.action == 'write':
        mats = {}
        for n in names:
            job = render.Job(core.load_scene(root / 'scenes' / f'{n}.scene.json'))
            mats[n] = {str(i): job.motion_matrices(i) for i in range(job.count)}
            (gold_dir / n).mkdir(parents=True, exist_ok=True)
            for i in manifest[n]:
                Image.fromarray(job.alpha_frame(i), 'RGBA').save(gold_dir / n / f'{i:04d}.png', compress_level=9)
            print(n, job.count, 'frames of matrices,', len(manifest[n]), 'golden frames')
        if prog == 'fx':
            vals = json.loads((gold_dir / 'values.json').read_text()) if (gold_dir / 'values.json').exists() else {}
            for n in names:
                vals[n] = fx_values(core.load_scene(root / 'scenes' / f'{n}.scene.json'))
            (gold_dir / 'values.json').write_text(json.dumps(vals, separators=(',', ':')) + '\n')
        old = json.loads((gold_dir / 'matrices.json').read_text()) if (gold_dir / 'matrices.json').exists() else {}
        old.update(mats)
        (gold_dir / 'matrices.json').write_text(json.dumps(old, indent=None, separators=(',', ':')) + '\n')
        return 0
    gold_m = json.loads((gold_dir / 'matrices.json').read_text())
    gold_v = json.loads((gold_dir / 'values.json').read_text()) if prog == 'fx' else None
    test_v = json.loads(Path(o.test_values).read_text()) if getattr(o, 'test_values', None) else None
    test_m = json.loads(Path(o.test_matrices).read_text()) if o.test_matrices else None
    report, fails = {}, 0
    for n in names:
        job = render.Job(core.load_scene(root / 'scenes' / f'{n}.scene.json'))
        frames = test_m[n] if test_m else {str(i): job.motion_matrices(i) for i in range(job.count)}
        rest = job.r.rest_boxes(0.0)
        bad = [f for f in gold_m[n] if f not in frames or not _close(gold_m[n][f], frames[f])]
        if gold_v is not None:
            tv = test_v[n] if test_v else fx_values(job.sc)
            if not _close(gold_v[n], tv):
                bad.append('values')
        r = {'matrices': {'frames': len(gold_m[n]), 'mismatched': bad[:10], 'ok': not bad}, 'frames': {}}
        for i in manifest[n]:
            gold = np.array(Image.open(gold_dir / n / f'{i:04d}.png').convert('RGBA'))
            if o.test_frames:
                test = np.array(Image.open(Path(o.test_frames) / n / f'{i:04d}.png').convert('RGBA'))
            else:
                test = job.alpha_frame(i)
            rows = gold_m[n][str(i)]
            regions = actor_screen_regions(rows, rest)
            r['frames'][i] = raster_check(gold, test, _exact_tier(rows), regions)
        ok = r['matrices']['ok'] and all(v['ok'] for v in r['frames'].values())
        fails += not ok
        report[n] = r
        print(f"{'PASS' if ok else 'FAIL'} {n}: matrices {'ok' if not bad else f'{len(bad)} frames differ'}; " +
              ', '.join(f"{i}:{v['mode'][0]}{'' if v['ok'] else '!'}" + (f" ssim {v['ssim']:.4f}" if 'ssim' in v else '') + (' shift-warn' if v.get('warnShift') else '')
                        for i, v in r['frames'].items()))
    if o.out:
        Path(o.out).mkdir(parents=True, exist_ok=True)
        (Path(o.out) / 'report.json').write_text(json.dumps(report, indent=1, default=float))
    return 1 if fails else 0


FX_TIMES = 'every frame of the scene plus 0.3 of a frame, so the sub-frame samples of a blur are covered'


def fx_values(sc):
    """{path: [[value at t] ...]} of every modified property at every frame time and a time a third of a frame
    later (what the native mirror must evaluate to, tier A of compare.py fx)."""
    import scene_fx
    fps = sc.design_fps
    n = int(round(sc.design_duration * fps))
    times = [i / fps for i in range(n + 1)] + [(i + 0.3) / fps for i in range(n)]
    return {'times': times, 'values': scene_fx.contract(sc, times)}


MASKS = HERE / 'masks'
SUM_TOL = 1e-7


def _close_tol(a, b, tol):
    if a is None or b is None:
        return a is b
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(_close_tol(a[k], b[k], tol) for k in a)
    if isinstance(a, list):
        return len(a) == len(b) and all(_close_tol(x, y, tol) for x, y in zip(a, b))
    if isinstance(a, (int, float)):
        return abs(float(a) - float(b)) <= tol * max(1.0, abs(float(a)))
    return a == b


def _contract_close(gold, test):
    """Outlines (key "poly") to REL_TOL, everything else (the sums) to SUM_TOL."""
    if isinstance(gold, dict):
        if not isinstance(test, dict) or gold.keys() != test.keys():
            return False
        return all(_close_tol(gold[k], test[k], REL_TOL) if k == 'poly' else _contract_close(gold[k], test[k]) for k in gold)
    if isinstance(gold, list):
        return isinstance(test, list) and len(gold) == len(test) and all(_contract_close(x, y) for x, y in zip(gold, test))
    return _close_tol(gold, test, SUM_TOL)


def masks_main(argv):
    ap = argparse.ArgumentParser(prog='compare.py masks')
    ap.add_argument('action', choices=('check', 'write'))
    ap.add_argument('--test-contract', help='JSON in the contract.json layout (from the native mirror)')
    ap.add_argument('--test-frames', help='folder with <scene>/NNNN.png alpha frames (from the native mirror)')
    ap.add_argument('--scene', action='append', help='limit to these scene names')
    ap.add_argument('--out', help='folder for report.json')
    o = ap.parse_args(argv)
    gold_dir = MASKS / 'golden'
    manifest = json.loads((gold_dir / 'manifest.json').read_text())
    names = [n for n in manifest if not o.scene or n in o.scene]
    if o.action == 'write':
        old = json.loads((gold_dir / 'contract.json').read_text()) if (gold_dir / 'contract.json').exists() else {}
        par = json.loads((gold_dir / 'params.json').read_text()) if (gold_dir / 'params.json').exists() else {}
        for n in names:
            job = render.Job(core.load_scene(MASKS / 'scenes' / f'{n}.scene.json'))
            old[n], par[n] = {}, {}
            (gold_dir / n).mkdir(parents=True, exist_ok=True)
            for i in manifest[n]:
                old[n][str(i)] = job.mask_contract(i)
                par[n][str(i)] = job.mask_params(i)
                Image.fromarray(job.alpha_frame(i), 'RGBA').save(gold_dir / n / f'{i:04d}.png', compress_level=9)
            print(n, len(manifest[n]), 'golden frames')
        (gold_dir / 'contract.json').write_text(json.dumps(old, separators=(',', ':')) + '\n')
        (gold_dir / 'params.json').write_text(json.dumps(par, separators=(',', ':'), default=float) + '\n')
        return 0
    gold_c = json.loads((gold_dir / 'contract.json').read_text())
    test_c = json.loads(Path(o.test_contract).read_text()) if o.test_contract else None
    report, fails = {}, 0
    for n in names:
        job = render.Job(core.load_scene(MASKS / 'scenes' / f'{n}.scene.json'))
        bad = [f for f in gold_c[n] if not _contract_close(gold_c[n][f], (test_c[n].get(f) if test_c else job.mask_contract(int(f))))]
        r = {'contract': {'frames': len(gold_c[n]), 'mismatched': bad, 'ok': not bad}, 'frames': {}}
        for i in manifest[n]:
            gold = np.array(Image.open(gold_dir / n / f'{i:04d}.png').convert('RGBA'))
            test = (np.array(Image.open(Path(o.test_frames) / n / f'{i:04d}.png').convert('RGBA')) if o.test_frames
                    else job.alpha_frame(i))
            r['frames'][i] = raster_check(gold, test, False, None)
        ok = r['contract']['ok'] and all(v['ok'] for v in r['frames'].values())
        fails += not ok
        report[n] = r
        print(f"{'PASS' if ok else 'FAIL'} {n}: contract {'ok' if not bad else 'differs at frames ' + ','.join(bad)}; " +
              ', '.join(f"{i}:{'' if v['ok'] else '!'}ssim {v['ssim']:.4f}" for i, v in r['frames'].items()))
    if o.out:
        Path(o.out).mkdir(parents=True, exist_ok=True)
        (Path(o.out) / 'report.json').write_text(json.dumps(report, indent=1, default=float))
    return 1 if fails else 0


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv and argv[0] == 'motion':
        return motion_main(argv[1:])
    if argv and argv[0] == 'masks':
        return masks_main(argv[1:])
    if argv and argv[0] == 'fx':
        return motion_main(argv[1:], HERE / 'fx', 'fx')
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--ref', required=True); ap.add_argument('--test', required=True)
    ap.add_argument('--scene', required=True); ap.add_argument('--out', required=True)
    ap.add_argument('--frames', default=','.join(map(str, DEFAULT_FRAMES)))
    ap.add_argument('--ssim', type=float, default=0.97, help='minimum SSIM per actor region')
    ap.add_argument('--pos', type=float, default=0.5, help='largest position error per actor, px')
    ap.add_argument('--margin', type=int, default=20, help='px added around each actor region')
    ap.add_argument('--param', action='append')
    o = ap.parse_args(argv)
    frames = [int(v) for v in o.frames.split(',')]
    sc = core.load_scene(o.scene, render.parse_params(o.param))
    fps = sc.design_fps
    ref, nref = decode(o.ref, set(frames)); tst, ntst = decode(o.test, set(frames))
    out = Path(o.out); out.mkdir(parents=True, exist_ok=True)
    rows, fails, sheet = [], [], []
    for i in frames:
        if i not in ref or i not in tst:
            fails.append(f'frame {i} missing (ref {nref} frames, test {ntst})'); continue
        a, b = ref[i], tst[i]
        rows.append({'frame': i, 'actor': '*frame*', 'visible': 1, 'ssim': round(ssim(a, b), 5),
                     'psnr': round(psnr(a, b), 2), 'maxdiff': int(np.abs(a.astype(int) - b).max()), 'dx': '', 'dy': '', 'pos_err': ''})
        for aid, (x0, y0, x1, y1, vis) in actor_regions(sc, i / fps, o.margin).items():
            ra, rb = a[y0:y1, x0:x1], b[y0:y1, x0:x1]
            s, p = ssim(ra, rb), psnr(ra, rb)
            md = int(np.abs(ra.astype(int) - rb).max())
            row = {'frame': i, 'actor': aid, 'visible': round(vis, 3), 'ssim': round(s, 5), 'psnr': round(p, 2), 'maxdiff': md,
                   'dx': '', 'dy': '', 'pos_err': ''}
            if vis > 0.05:
                dx, dy = shift(ra, rb)
                row.update(dx=round(dx, 3), dy=round(dy, 3), pos_err=round(float(np.hypot(dx, dy)), 3))
                if s < o.ssim:
                    fails.append(f'frame {i} {aid}: SSIM {s:.4f} < {o.ssim}')
                if np.hypot(dx, dy) > o.pos:
                    fails.append(f'frame {i} {aid}: position error {np.hypot(dx, dy):.2f}px > {o.pos}')
            rows.append(row)
        sheet.append((i, a, b))
    with open(out / 'report.csv', 'w', newline='', encoding='utf-8') as fh:
        w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()) if rows else ['frame'])
        w.writeheader(); w.writerows(rows)
    fr = [r for r in rows if r['actor'] == '*frame*']
    act = [r for r in rows if r['actor'] != '*frame*' and r['pos_err'] != '']
    summary = {
        'ref': str(o.ref), 'test': str(o.test), 'scene': sc.raw['id'], 'frames': frames,
        'thresholds': {'ssim': o.ssim, 'pos_px': o.pos},
        'frame_psnr': {r['frame']: r['psnr'] for r in fr}, 'frame_ssim': {r['frame']: r['ssim'] for r in fr},
        'actor_ssim_min': min((r['ssim'] for r in act), default=None),
        'actor_pos_err_max': max((r['pos_err'] for r in act), default=None),
        'pass': not fails, 'failures': fails[:50]}
    (out / 'summary.json').write_text(json.dumps(summary, indent=1) + '\n', encoding='utf-8')
    # contact sheet: reference | test | |difference| x8
    tw, th = 480, 270
    cs = Image.new('RGB', (tw * 3 + 16, (th + 22) * len(sheet) + 4), (236, 236, 232))
    d = ImageDraw.Draw(cs)
    for k, (i, a, b) in enumerate(sheet):
        diff = np.clip(np.abs(a.astype(int) - b.astype(int)) * 8, 0, 255).astype(np.uint8)
        for j, im in enumerate((a, b, diff)):
            p = Image.fromarray(cv2.cvtColor(im, cv2.COLOR_BGR2RGB)).resize((tw, th), Image.Resampling.LANCZOS)
            cs.paste(p, (4 + j * (tw + 4), 4 + k * (th + 22)))
        f = next(r for r in fr if r['frame'] == i)
        d.text((8, 4 + k * (th + 22) + th + 4), f'frame {i}  t={i / fps:.2f}s   PSNR {f["psnr"]} dB   SSIM {f["ssim"]}   '
               'reference | test | difference x8', fill=(20, 20, 20))
    cs.save(out / 'contact.jpg', quality=90)
    print(json.dumps({k: summary[k] for k in ('scene', 'frame_psnr', 'frame_ssim', 'actor_ssim_min', 'actor_pos_err_max', 'pass')}))
    return 0 if not fails else 1


if __name__ == '__main__':
    sys.exit(main())
