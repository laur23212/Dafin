"""Scene Title v2 masks and track mattes (docs/scene-titles.md, "Masks and mattes (v2)").

Pure Python + numpy, no pixels of the scene itself: this file turns mask definitions into a
coverage plane (float64, 0..1, the size of the frame) and a track matte into a plane. `render.py`
multiplies a drawn actor by those planes. The native mirror (`core/scene/SceneMaskKernel.*`) is
Qt-free and must give the same numbers: `test_mask_kernel.py` compiles it and compares.

Conventions (all in the spec):
- a mask path lives in the actor's own design coordinates (the space its v1 geometry is in), is
  evaluated *before* projection: its vertices go through the actor's homography H and are
  rasterised in output pixels. Expansion and feather are output pixels too;
- masks combine in list order: `add` (union), `subtract`, `intersect`; the first must be `add`;
- a mask is shape -> expansion -> feather -> opacity/invert, then combined (see `combine`);
- pixel i spans [i, i+1) (Skia's), as everywhere in v2.
"""
from __future__ import annotations

import math

import numpy as np

import scene_core as core
from scene_core import SceneError

MASK_SHAPES = ('rect', 'ellipse', 'path')
MASK_MODES = ('add', 'subtract', 'intersect')
MATTE_MODES = ('alpha', 'luma')
MASK_KEYS = {'id', 'shape', 'mode', 'box', 'center', 'radii', 'rotationDeg', 'points', 'feather', 'expansion',
             'opacity', 'invert', 'enabled'}
MATTE_KEYS = {'source', 'mode', 'invert', 'hideSource', 'enabled'}
MAX_MASKS = 32
MAX_POINTS = 512
ELLIPSE_SEGMENTS = 256     # the flattening of an ellipse (fixed, so both renderers agree)
SUBSCANLINES = 8           # vertical samples per pixel row; horizontal coverage is exact
MITER_LIMIT = 4.0          # an expansion never moves a vertex further than 4 x |expansion|
W_CLIP = 0.5               # homogeneous clip plane: vertices with W < W_CLIP are cut before the divide
MAX_FEATHER = 1000.0
MAX_EXPANSION = 2000.0
LUMA = (0.2126, 0.7152, 0.0722)  # Rec.709 weights, on the compositor's gamma-encoded values (conflict C2)

DEFAULTS = {'mode': 'add', 'feather': 0.0, 'expansion': 0.0, 'opacity': 1.0, 'invert': False, 'enabled': True,
            'rotationDeg': 0.0}


# ----------------------------------------------------------------------------------------------
# Tracks (same grammar as scene_motion: a constant or {"keys": [{"t", "v", "ease"}]}); the value
# of a key may be a nested list (a polygon is a list of [x, y]).

def _is_track(v):
    return isinstance(v, dict) and 'keys' in v


def _lerp(a, b, e):
    if isinstance(a, list):
        return [_lerp(x, y, e) for x, y in zip(a, b)]
    return float(a) + (float(b) - float(a)) * e


def value(v, t):
    if not _is_track(v):
        return v
    keys = v['keys']
    if t <= float(keys[0]['t']):
        return keys[0]['v']
    for a, b in zip(keys, keys[1:]):
        t0, t1 = float(a['t']), float(b['t'])
        if t < t1:
            e = core.ease_fn(a.get('ease'))((t - t0) / (t1 - t0))
            return _lerp(a['v'], b['v'], e)
    return keys[-1]['v']


def _shape_of(v):
    if isinstance(v, list):
        return [len(v)] + (_shape_of(v[0]) if v else [])
    return []


def _finite(v):
    if isinstance(v, list):
        return all(_finite(x) for x in v)
    return isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(float(v))


def _check_track(v, where):
    """Validates a track (or a constant); returns every value it can take."""
    if not _is_track(v):
        return [v]
    keys = v['keys']
    if not isinstance(keys, list) or not keys:
        raise SceneError(f'{where}: "keys" must be a non-empty list')
    last = -math.inf
    out = []
    for k in keys:
        if not isinstance(k, dict) or 't' not in k or 'v' not in k:
            raise SceneError(f'{where}: every key needs "t" and "v"')
        if not _finite(k['t']) or not float(k['t']) > last:
            raise SceneError(f'{where}: key times must increase strictly')
        last = float(k['t'])
        core.ease_fn(k.get('ease'))
        out.append(k['v'])
    return out


def key_times(a):
    """Every key time of an actor's mask fields (used for the hold rule)."""
    ts = []
    for m in a.get('masks', []) if isinstance(a.get('masks'), list) else []:
        for v in m.values():
            if _is_track(v):
                ts.extend(float(k['t']) for k in v['keys'] if isinstance(k, dict) and 't' in k)
    return ts


# ----------------------------------------------------------------------------------------------
# Validation (called by scene_motion.check_scene for every top-level actor)

def _num(v, where, lo=None, hi=None):
    if not _finite(v) or isinstance(v, list):
        raise SceneError(f'{where}: must be a finite number')
    f = float(v)
    if (lo is not None and f < lo) or (hi is not None and f > hi):
        raise SceneError(f'{where}: must be in [{lo:g}, {hi:g}]')


def _vec(v, n, where):
    if not isinstance(v, list) or len(v) != n or not _finite(v):
        raise SceneError(f'{where}: must be {n} numbers')


def check_mask(m, where):
    if not isinstance(m, dict):
        raise SceneError(f'{where}: a mask is an object')
    extra = set(m) - MASK_KEYS
    if extra:
        raise SceneError(f'{where}: unknown mask key {sorted(extra)[0]!r}')
    if not isinstance(m.get('id'), str) or not m['id']:
        raise SceneError(f'{where}: a mask needs a non-empty "id"')
    shape = m.get('shape')
    if shape not in MASK_SHAPES:
        raise SceneError(f'{where}: shape must be one of {", ".join(MASK_SHAPES)}')
    if m.get('mode', 'add') not in MASK_MODES:
        raise SceneError(f'{where}: mode must be one of {", ".join(MASK_MODES)}')
    for k in ('invert', 'enabled'):
        if k in m and not isinstance(m[k], bool):
            raise SceneError(f'{where}.{k}: must be true or false')
    ranges = {'feather': (0.0, MAX_FEATHER), 'expansion': (-MAX_EXPANSION, MAX_EXPANSION), 'opacity': (0.0, 1.0),
              'rotationDeg': (None, None)}
    for k, (lo, hi) in ranges.items():
        if k in m:
            for x in _check_track(m[k], f'{where}.{k}'):
                _num(x, f'{where}.{k}', lo, hi)
    need = {'rect': ('box',), 'ellipse': ('center', 'radii'), 'path': ('points',)}[shape]
    for k in ('box', 'center', 'radii', 'points'):
        if k in m and k not in need:
            raise SceneError(f'{where}: a {shape} mask has no "{k}"')
    for k in need:
        if k not in m:
            raise SceneError(f'{where}: a {shape} mask needs "{k}"')
    if shape == 'path' and 'rotationDeg' in m:
        raise SceneError(f'{where}: a path mask has no "rotationDeg"; move its points')
    if shape == 'rect':
        for x in _check_track(m['box'], f'{where}.box'):
            _vec(x, 4, f'{where}.box')
            if not (x[2] > x[0] and x[3] > x[1]):
                raise SceneError(f'{where}.box: x1 > x0 and y1 > y0 are needed')
    elif shape == 'ellipse':
        for x in _check_track(m['center'], f'{where}.center'):
            _vec(x, 2, f'{where}.center')
        for x in _check_track(m['radii'], f'{where}.radii'):
            _vec(x, 2, f'{where}.radii')
            if not (x[0] > 0 and x[1] > 0):
                raise SceneError(f'{where}.radii: both radii must be above 0')
    else:
        counts = set()
        for x in _check_track(m['points'], f'{where}.points'):
            if not isinstance(x, list) or not 3 <= len(x) <= MAX_POINTS:
                raise SceneError(f'{where}.points: 3 to {MAX_POINTS} points are needed')
            for p in x:
                _vec(p, 2, f'{where}.points')
            counts.add(len(x))
        if len(counts) > 1:
            raise SceneError(f'{where}.points: every key needs the same number of points')


def check_matte(a, by_id):
    mt = a['matte']
    where = f'{a["id"]}.matte'
    if not isinstance(mt, dict):
        raise SceneError(f'{where}: a matte is an object')
    extra = set(mt) - MATTE_KEYS
    if extra:
        raise SceneError(f'{where}: unknown matte key {sorted(extra)[0]!r}')
    src = mt.get('source')
    if src not in by_id:
        raise SceneError(f'{where}: source {src!r} does not exist')
    if src == a['id']:
        raise SceneError(f'{where}: an actor cannot be its own matte')
    tgt = by_id[src]
    if tgt['type'] in ('camera', 'null'):
        raise SceneError(f'{where}: a {tgt["type"]} draws nothing and cannot be a matte')
    if tgt.get('_parent') is not None:
        raise SceneError(f'{where}: source {src!r} sits inside a group; use the group as the matte')
    if mt.get('mode', 'alpha') not in MATTE_MODES:
        raise SceneError(f'{where}: mode must be one of {", ".join(MATTE_MODES)}')
    for k in ('invert', 'hideSource', 'enabled'):
        if k in mt and not isinstance(mt[k], bool):
            raise SceneError(f'{where}.{k}: must be true or false')


def check_actor(a, by_id):
    """Refuses what the spec refuses for one top-level actor's `masks` and `matte`."""
    if 'masks' not in a and 'matte' not in a:
        return
    if a['type'] in ('camera', 'null'):
        raise SceneError(f'{a["id"]}: a {a["type"]} draws nothing; masks and mattes need a drawing actor')
    if 'masks' in a:
        ms = a['masks']
        if not isinstance(ms, list) or len(ms) > MAX_MASKS:
            raise SceneError(f'{a["id"]}.masks: a list of at most {MAX_MASKS} masks')
        ids = set()
        for i, m in enumerate(ms):
            check_mask(m, f'{a["id"]}.masks[{i}]')
            if m['id'] in ids:
                raise SceneError(f'{a["id"]}.masks[{i}]: duplicate mask id {m["id"]!r}')
            ids.add(m['id'])
        if ms and ms[0].get('mode', 'add') != 'add':
            raise SceneError(f'{a["id"]}.masks[0]: the first mask must be "add"')
    if 'matte' in a:
        check_matte(a, by_id)


def check_cycles(sc, by_id):
    for a in sc.actors:
        seen, cur = [], a
        while isinstance(cur.get('matte'), dict) and cur['matte'].get('source') in by_id:
            if cur['id'] in seen:
                raise SceneError(f'{a["id"]}: matte cycle ({" -> ".join(seen + [cur["id"]])}): '
                                 'each layer would be cut by the next, so use a different matte layer')
            seen.append(cur['id'])
            cur = by_id[cur['matte']['source']]


# ----------------------------------------------------------------------------------------------
# Geometry

def _f(m, k, t):
    return value(m[k], t) if k in m else DEFAULTS[k]


def flatten(m, t):
    """The mask's outline in the actor's own coordinates: an (N, 2) float64 array (N >= 3)."""
    shape = m['shape']
    rot = math.radians(float(_f(m, 'rotationDeg', t))) if shape != 'path' else 0.0
    if shape == 'path':
        return np.array(value(m['points'], t), dtype=np.float64).reshape(-1, 2)
    if shape == 'rect':
        x0, y0, x1, y1 = (float(v) for v in value(m['box'], t))
        c = np.array([(x0 + x1) / 2.0, (y0 + y1) / 2.0])
        p = np.array([[x0, y0], [x1, y0], [x1, y1], [x0, y1]], dtype=np.float64)
    else:
        c = np.array([float(v) for v in value(m['center'], t)])
        rx, ry = (float(v) for v in value(m['radii'], t))
        a = (2.0 * math.pi / ELLIPSE_SEGMENTS) * np.arange(ELLIPSE_SEGMENTS, dtype=np.float64)
        p = np.stack([c[0] + rx * np.cos(a), c[1] + ry * np.sin(a)], axis=1)
    if rot != 0.0:
        cs, sn = math.cos(rot), math.sin(rot)
        d = p - c
        p = np.stack([c[0] + cs * d[:, 0] - sn * d[:, 1], c[1] + sn * d[:, 0] + cs * d[:, 1]], axis=1)
    return p


def project(poly, H):
    """The outline through the homography H (3x3), cut at W_CLIP, divided. None if nothing is left."""
    if H is None:
        return None
    P = np.concatenate([poly, np.ones((len(poly), 1))], axis=1) @ np.asarray(H, dtype=np.float64).T  # (N, 3) X Y W
    out = []
    n = len(P)
    for i in range(n):
        p, q = P[i], P[(i + 1) % n]
        pin, qin = p[2] >= W_CLIP, q[2] >= W_CLIP
        if pin:
            out.append(p)
        if pin != qin:
            s = (W_CLIP - p[2]) / (q[2] - p[2])
            out.append(p + (q - p) * s)
    if len(out) < 3:
        return None
    out = np.array(out)
    return out[:, :2] / out[:, 2:3]


def signed_area(p):
    x, y = p[:, 0], p[:, 1]
    return 0.5 * float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y))


def _dedupe(p):
    keep = [0]
    for i in range(1, len(p)):
        if np.hypot(*(p[i] - p[keep[-1]])) > 1e-9:
            keep.append(i)
    while len(keep) > 1 and np.hypot(*(p[keep[0]] - p[keep[-1]])) <= 1e-9:
        keep.pop()
    return p[keep]


def offset(p, e):
    """Moves every edge outward by e px (inward when negative), mitred, each vertex by at most
    MITER_LIMIT x |e|. Returns None when the result is empty (the outline collapsed or turned over)."""
    if e == 0.0:
        return p
    p = _dedupe(p)
    n = len(p)
    if n < 3:
        return None
    a0 = signed_area(p)
    if a0 == 0.0:
        return None
    sgn = 1.0 if a0 > 0 else -1.0  # y-down: a positive signed area runs clockwise on screen
    d = np.roll(p, -1, axis=0) - p
    ln = np.hypot(d[:, 0], d[:, 1])
    nrm = np.stack([d[:, 1], -d[:, 0]], axis=1) / ln[:, None] * sgn  # outward normal of edge i (p[i] -> p[i+1])
    nprev = np.roll(nrm, 1, axis=0)
    s = nprev + nrm
    den = 1.0 + np.sum(nprev * nrm, axis=1)
    den = np.maximum(den, 1e-12)
    v = s / den[:, None] * e
    mag = np.hypot(v[:, 0], v[:, 1])
    lim = MITER_LIMIT * abs(e)
    scale = np.where(mag > lim, lim / np.maximum(mag, 1e-300), 1.0)
    q = p + v * scale[:, None]
    a1 = signed_area(q)
    if a1 == 0.0 or (a1 > 0) != (a0 > 0):
        return None
    return q


def rasterize(p, width, height):
    """Coverage of the outline p (N, 2) in a width x height plane: non-zero winding, exact in x,
    SUBSCANLINES samples per pixel row in y. float64 in [0, 1]."""
    cov = np.zeros((height, width), dtype=np.float64)
    if p is None or len(p) < 3:
        return cov
    x0 = p[:, 0]
    y0 = p[:, 1]
    x1 = np.roll(x0, -1)
    y1 = np.roll(y0, -1)
    up = (y0 <= y1)
    ylo = np.where(up, y0, y1)
    yhi = np.where(up, y1, y0)
    dirn = np.where(up, 1, -1).astype(np.int64)
    horizontal = y0 == y1
    row_lo = max(0, int(math.floor(float(np.min(y0)))))
    row_hi = min(height - 1, int(math.floor(float(np.max(y0)))))
    if row_lo > row_hi:
        return cov
    inv = 1.0 / SUBSCANLINES
    for row in range(row_lo, row_hi + 1):
        diff = np.zeros(width + 1, dtype=np.float64)
        part = np.zeros(width, dtype=np.float64)
        for j in range(SUBSCANLINES):
            ys = row + (j + 0.5) * inv
            hit = (~horizontal) & (ylo <= ys) & (ys < yhi)
            if not hit.any():
                continue
            idx = np.nonzero(hit)[0]
            xs = x0[idx] + (ys - y0[idx]) * (x1[idx] - x0[idx]) / (y1[idx] - y0[idx])
            order = np.argsort(xs, kind='stable')
            xs = xs[order]
            wd = dirn[idx][order]
            wind = 0
            for k in range(len(xs) - 1):
                wind += int(wd[k])
                if wind == 0:
                    continue
                xa, xb = float(xs[k]), float(xs[k + 1])
                xa = max(xa, 0.0)
                xb = min(xb, float(width))
                if xb <= xa:
                    continue
                ia, ib = int(math.floor(xa)), int(math.floor(xb))
                if ia == ib:
                    part[ia] += (xb - xa) * inv
                else:
                    part[ia] += (ia + 1 - xa) * inv
                    if ib < width:
                        part[ib] += (xb - ib) * inv
                    diff[ia + 1] += inv
                    diff[ib] -= inv
        cov[row] = np.minimum(1.0, part + np.cumsum(diff)[:width])
    return cov


def feather(cov, f):
    """Gaussian blur of the coverage, sigma = f / 2 px, kernel radius ceil(3 sigma), border clamped."""
    if f <= 0.0:
        return cov
    sigma = f / 2.0
    r = int(math.ceil(3.0 * sigma))
    k = np.exp(-(np.arange(-r, r + 1, dtype=np.float64) ** 2) / (2.0 * sigma * sigma))
    k /= k.sum()
    h, w = cov.shape
    ys, xs = np.nonzero(cov)
    if len(ys) == 0:
        return cov
    # Only the box the blur can reach is touched; outside it the plane keeps its edge value.
    y0, y1 = max(0, ys.min() - r), min(h, ys.max() + r + 1)
    x0, x1 = max(0, xs.min() - r), min(w, xs.max() + r + 1)
    out = cov.copy()
    sub = cov[y0:y1, x0:x1]
    pad = np.pad(sub, ((0, 0), (r, r)), mode='edge')
    tmp = np.zeros_like(sub)
    for i, wk in enumerate(k):
        tmp += wk * pad[:, i:i + sub.shape[1]]
    pad = np.pad(tmp, ((r, r), (0, 0)), mode='edge')
    res = np.zeros_like(sub)
    for i, wk in enumerate(k):
        res += wk * pad[i:i + sub.shape[0], :]
    out[y0:y1, x0:x1] = res
    return out


def mask_polygon(m, t, H):
    """The mask's final outline at time t: flattened, projected through H, expanded. (N, 2) or None."""
    poly = project(flatten(m, t), H)
    if poly is not None:
        poly = offset(poly, float(_f(m, 'expansion', t)))
    return poly


def mask_plane(m, t, H, width, height, poly=False):
    """One mask's coverage (after expansion, feather and invert, before opacity), float64 (height, width)."""
    p = mask_polygon(m, t, H)
    cov = rasterize(p, width, height)
    cov = feather(cov, float(_f(m, 'feather', t)))
    if _f(m, 'invert', t):
        cov = 1.0 - cov
    return (cov, p) if poly else cov


def combine(planes):
    """planes: [(mode, coverage, opacity)] of the enabled masks, in list order. The first seeds the
    accumulator whatever its mode says (as the clip masks of the editor do). Returns None for an
    empty list (no mask: the actor is not cut)."""
    acc = None
    for mode, c, o in planes:
        if acc is None:
            acc = c * o
        elif mode == 'add':
            e = c * o
            acc = acc + e - acc * e
        elif mode == 'subtract':
            acc = acc * (1.0 - c * o)
        else:  # intersect
            acc = acc * (1.0 - o + o * c)
    return acc


def evaluate(masks, t, H, width, height, rec=None):
    """The combined plane of an actor's masks at design time t, or None when there is nothing to cut.
    rec (a list) gets {"id", "poly", "sum"} per enabled mask: the contract the native mirror prints."""
    planes = []
    for m in masks:
        if m.get('enabled', True) is False:
            continue
        cov, poly = mask_plane(m, t, H, width, height, poly=True)
        planes.append((m.get('mode', 'add'), cov, float(_f(m, 'opacity', t))))
        if rec is not None:
            rec.append({'id': m['id'], 'poly': None if poly is None else poly.tolist(), 'sum': float(cov.sum())})
    return combine(planes)


# ----------------------------------------------------------------------------------------------
# Track mattes

def matte_plane(layer, mode, invert):
    """layer: float32 premultiplied RGBA (h, w, 4) of the matte source. Returns the (h, w) matte:
    alpha, or alpha * Rec.709 luma of the unpremultiplied colour (zero alpha gives zero); inverted
    is 1 - matte."""
    a = layer[:, :, 3].astype(np.float64)
    if mode == 'luma':
        rgb = layer[:, :, :3].astype(np.float64)
        un = np.where(a[:, :, None] > 0, rgb / np.maximum(a[:, :, None], 1e-12), 0.0)
        m = a * (LUMA[0] * un[:, :, 0] + LUMA[1] * un[:, :, 1] + LUMA[2] * un[:, :, 2])
    else:
        m = a
    m = np.clip(m, 0.0, 1.0)
    return 1.0 - m if invert else m
