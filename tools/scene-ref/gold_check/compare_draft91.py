"""Native Stage 91–103 titles (draft91_check) against the reference (drafts.py): SSIM over the ink,
composited on black and on mid grey (the lower of the two), and the ink-centre offset, per frame.

python3 compare_draft91.py [f=10,20,40,65,135] [text=… secondary=… color=#… …] 95A 98C …
python3 compare_draft91.py --mp4 <package effects dir> … : also against the approved preview MP4 (its
frames over the scene's preview colour, SSIM over the whole frame for native and for the reference;
the titles whose scripts call OpenCV are judged there, as the lab's OpenCV 5 is not the proofs' 4).
"""
import glob
import subprocess
import sys
from pathlib import Path

import numpy as np
from skimage.metrics import structural_similarity as ssim

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import render  # noqa: E402
import scene_core as core  # noqa: E402

args = sys.argv[1:]
FR = [10, 20, 40, 65, 135]
mp4dir = None
params = {}
names = []
while args:
    a = args.pop(0)
    if a.startswith('f='):
        FR = [int(v) for v in a[2:].split(',')]
    elif a == '--mp4':
        mp4dir = Path(args.pop(0))
    elif '=' in a:
        k, v = a.split('=', 1)
        params[k] = v
    else:
        names.append(a)


def mp4_frame(asset, n):
    p = glob.glob(str(mp4dir / f'{asset}*' / 'output' / '*.mp4'))[0]
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-vf', f'select=eq(n\\,{n})', '-vframes', '1', '-f', 'rawvideo',
                          '-pix_fmt', 'rgb24', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(1080, 1920, 3).astype(np.float32)


worst = 1.0
for name in names:
    p = HERE.parent / 'scenes' / f'{name}.scene.json'
    sc = core.load_scene(p, params or None) if params else core.load_scene(p)
    fps = sc.raw['timing']['fps']
    subprocess.run([str(HERE / 'draft91_check'), str(p), str(fps)] + [f'{k}={v}' for k, v in params.items()] + [str(f) for f in FR], check=True)
    r = render.make_renderer(sc)
    bgc = np.array(sc.raw['preview']['background'].get('color', [0, 0, 0]), np.float32)
    res = []
    for f in FR:
        a = np.asarray(r.draw(f / fps).convert('RGBA')).astype(np.float32)
        b = np.fromfile(f'out_{f:04d}.rgba', np.uint8).reshape(1080, 1920, 4).astype(np.float32)
        m = (a[..., 3] > 8) | (b[..., 3] > 8)
        if not m.any():
            res.append('empty')
            continue
        ys, xs = np.where(m)
        y0, y1, x0, x1 = max(0, ys.min() - 10), min(1080, ys.max() + 11), max(0, xs.min() - 10), min(1920, xs.max() + 11)
        s = 1.0
        for bg in (0.0, 128.0):
            ca = (a[..., :3] * a[..., 3:] / 255 + bg * (1 - a[..., 3:] / 255))[y0:y1, x0:x1].mean(axis=2)
            cb = (b[..., :3] * b[..., 3:] / 255 + bg * (1 - b[..., 3:] / 255))[y0:y1, x0:x1].mean(axis=2)
            s = min(s, ssim(ca, cb, data_range=255))
        wa, wb = a[..., 3][y0:y1, x0:x1], b[..., 3][y0:y1, x0:x1]
        yy, xx = np.mgrid[y0:y1, x0:x1]
        off = 0.0
        if wa.sum() > 0 and wb.sum() > 0:
            off = float(np.hypot((xx * wa).sum() / wa.sum() - (xx * wb).sum() / wb.sum(), (yy * wa).sum() / wa.sum() - (yy * wb).sum() / wb.sum()))
        cell = f'{s:.3f}/{off:.2f}px'
        if mp4dir is not None:
            v = mp4_frame(sc.raw['source']['asset'], f)
            comp = lambda x: (x[..., :3] * x[..., 3:] / 255 + bgc * (1 - x[..., 3:] / 255))[y0:y1, x0:x1].mean(axis=2)
            vv = v[y0:y1, x0:x1].mean(axis=2)
            cell += f' mp4 n{ssim(comp(b), vv, data_range=255):.3f} r{ssim(comp(a), vv, data_range=255):.3f}'
        worst = min(worst, s)
        res.append(cell)
    print(name, ' '.join(res), flush=True)
print('worst SSIM', f'{worst:.3f}')
