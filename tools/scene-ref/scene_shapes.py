"""Scene Title v2 shapes: the `path` actor and its operators (trim, dashes, Offset Path, Merge Paths,
Repeater).

Spec: docs/scene-titles.md, part "Shapes and operators (v2)". Pure Python + numpy, binary64, no
Qt. The geometry (flatten, trim, dash, offset, repeater matrices) is mirrored in C++ by
`core/scene/SceneShapes.*` and compared to 1e-9 (relative) against `shapes/golden/geometry.json`
(`test_shapes.py`). Pixels (stroke and fill coverage, Merge Paths) are tier B: SSIM against the
golden frames, because the native side draws with Skia.

Conventions
- design px, +X right, +Y down; angles in degrees, positive = clockwise on screen (like actors);
- a node is {"p": [x, y], "in": [dx, dy], "out": [dx, dy]}, handles relative to the node;
  `points: [[x, y], ...]` is the same with zero handles;
- a segment is a straight line when both of its handles are zero, else a cubic flattened with
  FLATTEN_STEPS uniform steps in t (the end point of every step is kept, the start point once);
- a closed contour does not repeat its first point; the closing segment is part of it.
"""
from __future__ import annotations

import math

import cv2
import numpy as np

import scene_core as core
from scene_core import SceneError

FLATTEN_STEPS = 24
ROUND_JOIN_STEP = math.pi / 16
MAX_COPIES = 256
MAX_DASHES = 20000
MODES = ('add', 'subtract', 'intersect', 'exclude')
CAPS = ('butt', 'round', 'square')
JOINS = ('miter', 'round', 'bevel')
OPERATORS = ('offsetPath', 'mergePaths', 'repeater')
SS = 4  # supersampling of the reference rasteriser (tier B: not part of the contract)
EPS = 1e-12


class Contour:
    __slots__ = ('pts', 'closed', 'mode')

    def __init__(self, pts, closed, mode='add'):
        self.pts = np.asarray(pts, np.float64).reshape(-1, 2)
        self.closed = bool(closed)
        self.mode = mode


# ---------------------------------------------------------------------------- parsing

def _vec(v, where, n=2):
    if not isinstance(v, (list, tuple)) or len(v) != n or not all(isinstance(x, (int, float)) for x in v):
        raise SceneError(f'{where}: expected a list of {n} numbers')
    return [float(x) for x in v]


def _nodes_of(c, where):
    if 'nodes' in c:
        out = []
        for i, n in enumerate(c['nodes']):
            w = f'{where}.nodes[{i}]'
            out.append((_vec(n['p'], w + '.p'), _vec(n.get('in', [0, 0]), w + '.in'), _vec(n.get('out', [0, 0]), w + '.out')))
        return out
    if 'points' in c:
        return [(_vec(p, f'{where}.points[{i}]'), [0.0, 0.0], [0.0, 0.0]) for i, p in enumerate(c['points'])]
    raise SceneError(f'{where}: a path needs "nodes" or "points"')


def contour_specs(a):
    """The actor's contours as (nodes, closed, mode): `contours: [...]`, or the actor itself."""
    src = a['contours'] if 'contours' in a else [a]
    return [(_nodes_of(c, f'{a["id"]}[{i}]'), bool(c.get('closed', False)), c.get('mode', 'add'))
            for i, c in enumerate(src)]


def flatten(nodes, closed):
    """Nodes -> polyline points (n, 2). Binary64; the C++ mirror evaluates the same expressions."""
    n = len(nodes)
    segs = n if closed else n - 1
    pts = [list(nodes[0][0])]
    for i in range(segs):
        p0, _, o0 = nodes[i]
        p1, i1, _ = nodes[(i + 1) % n]
        if o0 == [0.0, 0.0] and i1 == [0.0, 0.0]:
            steps_pts = [p1]
        else:
            c0 = (p0[0] + o0[0], p0[1] + o0[1])
            c1 = (p1[0] + i1[0], p1[1] + i1[1])
            steps_pts = []
            for k in range(1, FLATTEN_STEPS + 1):
                t = k / FLATTEN_STEPS
                u = 1.0 - t
                a0, a1, a2, a3 = u * u * u, 3.0 * u * u * t, 3.0 * u * t * t, t * t * t
                steps_pts.append([a0 * p0[0] + a1 * c0[0] + a2 * c1[0] + a3 * p1[0],
                                  a0 * p0[1] + a1 * c0[1] + a2 * c1[1] + a3 * p1[1]])
        pts.extend(steps_pts)
    if closed and len(pts) > 1:
        pts.pop()  # the last point is the first again
    return _dedupe(np.array(pts, np.float64), closed)


def _dedupe(pts, closed):
    keep = [0]
    for i in range(1, len(pts)):
        if math.hypot(*(pts[i] - pts[keep[-1]])) > EPS:
            keep.append(i)
    if closed and len(keep) > 1 and math.hypot(*(pts[keep[-1]] - pts[keep[0]])) <= EPS:
        keep.pop()
    return pts[keep]


def contours_of(a, t=0.0):
    """Flattened contours of a path actor (before operators)."""
    return [Contour(flatten(nodes, closed), closed, mode) for nodes, closed, mode in contour_specs(a)]


# ---------------------------------------------------------------------------- arc length, trim, dash

def _edges(c):
    p = c.pts
    q = np.roll(p, -1, axis=0) if c.closed else p[1:]
    base = p if c.closed else p[:-1]
    return base, q


def length(c):
    if len(c.pts) < 2:
        return 0.0
    a, b = _edges(c)
    return float(sum(math.hypot(*(y - x)) for x, y in zip(a, b)))


def _point_list(c):
    """The closed contour as an open point list with the first point repeated."""
    return np.vstack([c.pts, c.pts[:1]]) if c.closed else c.pts


def slice_by_length(pts, d0, d1):
    """Sub-polyline of the open polyline `pts` between arc lengths d0 <= d1 (binary64)."""
    out, acc = [], 0.0
    for i in range(len(pts) - 1):
        a, b = pts[i], pts[i + 1]
        seg = math.hypot(*(b - a))
        s0, s1 = acc, acc + seg
        acc = s1
        if seg <= 0 or s1 < d0 or s0 > d1:
            continue
        lo, hi = max(d0, s0), min(d1, s1)
        if hi < lo:
            continue
        pa = a + (b - a) * ((lo - s0) / seg)
        pb = a + (b - a) * ((hi - s0) / seg)
        if not out:
            out.append(pa)
        elif math.hypot(*(out[-1] - pa)) > EPS:
            out.append(pa)
        if math.hypot(*(pb - out[-1])) > EPS or len(out) == 1:
            out.append(pb)
    return np.array(out) if len(out) >= 2 else None


def trim(c, start, end, offset=0.0):
    """Trim paths. start/end/offset are fractions of the contour length. A start above the end is
    swapped. A closed contour wraps (offset moves the window round it) and stays closed when the
    window covers all of it; an open one clamps to [0, 1] and ignores the offset."""
    L = length(c)
    if L <= 0:
        return []
    lo, hi = (start, end) if start <= end else (end, start)
    if c.closed:
        lo, hi = lo + offset, hi + offset
        if hi - lo >= 1.0 - 1e-12:
            return [c]
        lo0 = lo - math.floor(lo)
        hi0 = lo0 + (hi - lo)
        pl = _point_list(c)
        if hi0 <= 1.0:
            parts = [slice_by_length(pl, lo0 * L, hi0 * L)]
        else:
            parts = [slice_by_length(pl, lo0 * L, L), slice_by_length(pl, 0.0, (hi0 - 1.0) * L)]
    else:
        lo, hi = max(0.0, min(1.0, lo)), max(0.0, min(1.0, hi))
        if hi - lo <= 0 and not (lo == 0.0 and hi == 1.0):
            return []
        if lo == 0.0 and hi == 1.0:
            return [c]
        parts = [slice_by_length(c.pts, lo * L, hi * L)]
    return [Contour(p, False, c.mode) for p in parts if p is not None]


def dash(c, pattern, offset=0.0):
    """Dashes along a contour, starting at its first point. `pattern` is [on, off, ...] in px (an
    odd count is repeated); offset shifts the pattern. A closed contour is walked as an open one."""
    pat = [float(x) for x in pattern]
    if not pat or any(x < 0 for x in pat) or sum(pat) <= 0:
        raise SceneError('dash: the pattern needs non-negative lengths with a positive sum')
    if len(pat) % 2:
        pat = pat * 2
    L = length(c)
    pl = _point_list(c)
    period = sum(pat)
    pos = -(offset % period)
    out, i = [], 0
    while pos < L:
        ln = pat[i % len(pat)]
        if i % 2 == 0 and ln > 0:
            d0, d1 = max(0.0, pos), min(L, pos + ln)
            if d1 > d0:
                s = slice_by_length(pl, d0, d1)
                if s is not None:
                    out.append(Contour(s, False, c.mode))
        pos += ln
        i += 1
        if len(out) > MAX_DASHES or i > 4 * MAX_DASHES:
            raise SceneError(f'dash: more than {MAX_DASHES} dashes; use a longer pattern')
    return out


# ---------------------------------------------------------------------------- Offset Path

def signed_area(pts):
    x, y = pts[:, 0], pts[:, 1]
    return 0.5 * float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y))


def offset_closed(c, amount, join='miter', miter_limit=4.0):
    """Offset Path of a closed contour: positive grows, negative shrinks, whatever its winding.
    No self-intersection cleanup (like After Effects' Offset Paths): large negative amounts can
    cross over themselves. Returns a Contour."""
    p = c.pts
    n = len(p)
    if n < 3 or amount == 0:
        return c
    area = signed_area(p)
    if abs(area) <= EPS:
        raise SceneError('Offset Path: the contour has no area')
    sgn = 1.0 if area > 0 else -1.0
    d = np.roll(p, -1, axis=0) - p
    ln = np.hypot(d[:, 0], d[:, 1])
    d = d / ln[:, None]
    nrm = np.stack([sgn * d[:, 1], -sgn * d[:, 0]], axis=1)  # outward normal of edge i (p[i] -> p[i+1])
    out = []
    for i in range(n):
        k0 = (i - 1) % n  # edge arriving at vertex i
        n0, n1, P = nrm[k0], nrm[i], p[i]
        cross = d[k0][0] * d[i][1] - d[k0][1] * d[i][0]
        dot = float(n0 @ n1)
        convex = cross * sgn > 1e-12
        outer = convex if amount > 0 else (cross * sgn < -1e-12)
        den = 1.0 + dot
        if not outer or den < 1e-9:
            m = P + amount * (n0 + n1) / den if den >= 1e-9 else P + amount * n0
            out.append(m)
            continue
        if join == 'miter' and (1.0 / math.sqrt(den / 2.0)) <= miter_limit:
            out.append(P + amount * (n0 + n1) / den)
        elif join == 'round':
            ang = math.atan2(abs(n0[0] * n1[1] - n0[1] * n1[0]), dot)
            steps = max(1, math.ceil(ang / ROUND_JOIN_STEP - 1e-12))
            sdir = 1.0 if (n0[0] * n1[1] - n0[1] * n1[0]) > 0 else -1.0
            for k in range(steps + 1):
                th = sdir * ang * k / steps
                cs, sn = math.cos(th), math.sin(th)
                out.append(P + amount * np.array([n0[0] * cs - n0[1] * sn, n0[0] * sn + n0[1] * cs]))
        else:  # bevel, or a miter beyond its limit
            out.append(P + amount * n0)
            out.append(P + amount * n1)
    return Contour(_dedupe(np.array(out), True), True, c.mode)


# ---------------------------------------------------------------------------- Repeater

def repeater_copies(rep, base_opacity=1.0, anchor=(0.0, 0.0), t=0.0):
    """[(A (2x2), tvec (2,), opacity)] for copy i = 0..count-1, ascending (painted in this order).
    M_i = T(anchor) T(i*positionStep) Rz(i*rotationStepDeg) S(max(0, 1 + i*scaleStep)) T(-anchor);
    opacity_i = clamp(base * (1 + i*opacityStep), 0, 1)."""
    import scene_motion as motion
    count = int(rep.get('count', 1))
    pos = [float(x) for x in motion.value(rep.get('positionStep', [0, 0]), t)]
    rot = float(motion.value(rep.get('rotationStepDeg', 0.0), t))
    sc = float(motion.value(rep.get('scaleStep', 0.0), t))
    op = float(motion.value(rep.get('opacityStep', 0.0), t))
    anchor = rep.get('anchor', list(anchor))
    ax, ay = float(anchor[0]), float(anchor[1])
    out = []
    for i in range(count):
        s = max(0.0, 1.0 + i * sc)
        th = math.radians(i * rot)
        c, sn = math.cos(th), math.sin(th)
        A = np.array([[s * c, -s * sn], [s * sn, s * c]])
        tv = np.array([ax + i * pos[0] - (A[0, 0] * ax + A[0, 1] * ay),
                       ay + i * pos[1] - (A[1, 0] * ax + A[1, 1] * ay)])
        out.append((A, tv, min(1.0, max(0.0, base_opacity * (1.0 + i * op)))))
    return out


def repeater_chain(reps, base_opacity, anchor, t):
    """Repeaters apply in order and nest: the next one repeats the whole output of the previous (a
    row of copies, then a column of rows). Painted in ascending order of the last repeater, then the
    first. Product of the counts <= MAX_COPIES. Opacity is the clamped product."""
    copies = [(np.eye(2), np.zeros(2), 1.0)]
    for rep in reps:
        nxt = []
        for A2, t2, o2 in repeater_copies(rep, 1.0, anchor, t):
            for A1, t1, o1 in copies:
                nxt.append((A2 @ A1, A2 @ t1 + t2, o1 * o2))
        copies = nxt
    return [(A, tv, min(1.0, max(0.0, base_opacity * o))) for A, tv, o in copies]


# ---------------------------------------------------------------------------- the actor at time t

def stroke_of(a):
    s = a.get('stroke')
    if s is None:
        return None
    d = {'width': 1.0, 'cap': 'butt', 'join': 'miter', 'miterLimit': 4.0, 'dash': [], 'dashOffset': 0.0}
    d.update(s)
    return d


def trim_of(a, progress, t):
    """(start, end, offset) at time t. `progress` (the in/out channel) draws on: the end moves from
    start to end with it, so {"in": {"from": {"progress": 0}}} is a draw-on."""
    import scene_motion as motion
    tr = a.get('trim', {})
    s = float(motion.value(tr.get('start', 0.0), t))
    e = float(motion.value(tr.get('end', 1.0), t))
    off = float(motion.value(tr.get('offset', 0.0), t))
    lo, hi = (s, e) if s <= e else (e, s)
    return lo, lo + (hi - lo) * max(0.0, min(1.0, progress)), off


def geometry(a, t, progress=1.0, base_opacity=1.0):
    """Everything the actor draws at design time t, before pixels.

    Returns dict: fills (closed contours after offset/merge, nonzero-free: even-odd), strokes
    (open or closed polylines after trim and dashes), merged (bool: fills/strokes came from a
    raster merge), copies [(A, tvec, opacity)]."""
    import scene_motion as motion
    cs = contours_of(a, t)
    ops = a.get('operators', [])
    merged = False
    reps = []
    for op in ops:
        k = op['type']
        if k == 'offsetPath':
            amt = float(motion.value(op.get('amount', 0.0), t))
            cs = [offset_closed(c, amt, op.get('join', 'miter'), float(op.get('miterLimit', 4.0))) for c in cs]
        elif k == 'mergePaths':
            cs = merge_contours(cs)
            merged = True
        elif k == 'repeater':
            reps.append(op)
    box = bounds(cs)
    centre = [(box[0] + box[2]) / 2, (box[1] + box[3]) / 2]
    fills = [c for c in cs if c.closed] if a.get('fill') is not None else []
    st = stroke_of(a)
    strokes = []
    if st is not None and float(st['width']) > 0:
        s0, e0, off = trim_of(a, progress, t)
        for c in cs:
            for tc in (trim(c, s0, e0, off) if (s0, e0) != (0.0, 1.0) else [c]):
                strokes.extend(dash(tc, st['dash'], float(motion.value(st['dashOffset'], t))) if st['dash'] else [tc])
    copies = repeater_chain(reps, base_opacity, centre, t)
    return {'fills': fills, 'strokes': strokes, 'merged': merged, 'copies': copies, 'anchor': centre}


def bounds(cs):
    pts = np.vstack([c.pts for c in cs]) if cs else np.zeros((1, 2))
    return (float(pts[:, 0].min()), float(pts[:, 1].min()), float(pts[:, 0].max()), float(pts[:, 1].max()))


def rest_box(a):
    """Rest box for compare.py and the near-plane test: the contour bounds grown by the stroke
    half width (miter allowance), the offset amount and the repeater's reach."""
    cs = contours_of(a)
    x0, y0, x1, y1 = bounds(cs)
    st = stroke_of(a)
    pad = (float(st['width']) * max(1.0, float(st['miterLimit']) if st['join'] == 'miter' else 1.0) / 2 if st else 0.0) + 2
    for op in a.get('operators', []):
        if op['type'] == 'offsetPath':
            amt = op.get('amount', 0.0)
            vals = [k['v'] for k in amt['keys']] if isinstance(amt, dict) else [amt]
            pad += max(abs(float(v)) for v in vals)
    box = [x0 - pad, y0 - pad, x1 + pad, y1 + pad]
    reps = [op for op in a.get('operators', []) if op['type'] == 'repeater']
    if reps:
        cr0 = np.array([[box[0], box[1]], [box[2], box[1]], [box[2], box[3]], [box[0], box[3]]])
        allb = [box]
        for A, tv, _ in repeater_chain(reps, 1.0, ((x0 + x1) / 2, (y0 + y1) / 2), 0.0):
            cr = cr0 @ A.T + tv
            allb.append([cr[:, 0].min(), cr[:, 1].min(), cr[:, 0].max(), cr[:, 1].max()])
        box = [min(b[0] for b in allb), min(b[1] for b in allb), max(b[2] for b in allb), max(b[3] for b in allb)]
    return tuple(box)


# ---------------------------------------------------------------------------- validation

def check_actor(a, version):
    where = a['id']
    if version == 1:
        raise SceneError(f'{where}: path actors and operators need "version": 2')
    st = a.get('stroke')
    if st is not None:
        if st.get('cap', 'butt') not in CAPS:
            raise SceneError(f'{where}: stroke.cap must be one of {CAPS}')
        if st.get('join', 'miter') not in JOINS:
            raise SceneError(f'{where}: stroke.join must be one of {JOINS}')
        if not float(st.get('width', 1.0)) >= 0:
            raise SceneError(f'{where}: stroke.width must be >= 0')
        if float(st.get('miterLimit', 4.0)) < 1:
            raise SceneError(f'{where}: stroke.miterLimit must be >= 1')
    specs = contour_specs(a)
    for nodes, closed, mode in specs:
        if len(nodes) < 2:
            raise SceneError(f'{where}: a contour needs at least two nodes')
        if closed and len(nodes) < 3:
            raise SceneError(f'{where}: a closed contour needs at least three nodes')
        if mode not in MODES:
            raise SceneError(f'{where}: contour mode must be one of {MODES}')
    ops = a.get('operators', [])
    for i, op in enumerate(ops):
        k = op.get('type')
        if k not in OPERATORS:
            raise SceneError(f'{where}: unknown operator {k!r}')
        if k == 'repeater':
            if any(o['type'] != 'repeater' for o in ops[i:]):
                raise SceneError(f'{where}: repeaters must come after offsetPath and mergePaths')
            n = op.get('count', 1)
            if int(n) != n or not 1 <= n <= MAX_COPIES:
                raise SceneError(f'{where}: repeater.count must be an integer 1..{MAX_COPIES}')
        if k == 'offsetPath' and op.get('join', 'miter') not in JOINS:
            raise SceneError(f'{where}: offsetPath.join must be one of {JOINS}')
        if k in ('offsetPath', 'mergePaths') and any(not c for _, c, _ in specs):
            raise SceneError(f'{where}: {k} needs closed contours')
    prod = 1
    for o in ops:
        if o['type'] == 'repeater':
            prod *= int(o.get('count', 1))
    if prod > MAX_COPIES:
        raise SceneError(f'{where}: the repeaters make {prod} copies; the limit is {MAX_COPIES}')
    if any(m != 'add' for _, _, m in specs[:1]):
        raise SceneError(f'{where}: the first contour must be "add"')
    if any(m != 'add' for _, _, m in specs[1:]) and not any(o['type'] == 'mergePaths' for o in ops):
        raise SceneError(f'{where}: contour modes other than "add" need a mergePaths operator')
    import scene_motion as motion
    for k, v in (a.get('trim') or {}).items():
        motion.check_track(v, f'{where}.trim.{k}')


# ---------------------------------------------------------------------------- reference pixels

def _grid(box, w, h):
    x0, y0 = max(0, int(math.floor(box[0]))), max(0, int(math.floor(box[1])))
    x1, y1 = min(w, int(math.ceil(box[2])) + 1), min(h, int(math.ceil(box[3])) + 1)
    return x0, y0, x1, y1


def _scan(mask, pts, ox, oy, ss, even_odd=True, xor=False):
    """Point-sampled polygon fill: a sub-sample centre (k + 0.5, r + 0.5 on the ss grid; design x maps to
    (x - ox) * ss) is inside by the even-odd or the non-zero rule. Sets mask |= inside (or ^= with xor).
    Vectorised scanline crossing counts; no edge pixels are added (cv2.fillPoly is inclusive and biases
    areas by half an ss pixel of perimeter)."""
    P = (np.asarray(pts, np.float64) - [ox, oy]) * ss
    x0, y0 = P[:, 0], P[:, 1]
    x1, y1 = np.roll(x0, -1), np.roll(y0, -1)
    H, W = mask.shape
    ylo, yhi = np.minimum(y0, y1), np.maximum(y0, y1)
    rmin, rmax = max(0, int(math.ceil(ylo.min() - 0.5))), min(H - 1, int(math.floor(yhi.max() - 0.5)))
    if rmax < rmin:
        return
    rows = np.arange(rmin, rmax + 1) + 0.5
    cross = (ylo[:, None] <= rows[None, :]) & (rows[None, :] < yhi[:, None]) & (y0 != y1)[:, None]
    e, r = np.nonzero(cross)
    if len(e) == 0:
        return
    xc = x0[e] + (rows[r] - y0[e]) / (y1[e] - y0[e]) * (x1[e] - x0[e])
    col = np.clip(np.ceil(xc - 0.5).astype(np.int64), 0, W)
    d = np.ones(len(e), np.int32) if even_odd else np.where(y1[e] > y0[e], 1, -1).astype(np.int32)
    diff = np.zeros((rmax - rmin + 1, W + 1), np.int32)
    np.add.at(diff, (r, col), d)
    w = np.cumsum(diff, axis=1)[:, :W]
    inside = (w & 1).astype(bool) if even_odd else (w != 0)
    if xor:
        mask[rmin:rmax + 1] ^= inside
    else:
        mask[rmin:rmax + 1] |= inside


def _disc(c, r, n=24):
    th = np.arange(n) * (2 * math.pi / n)
    return c + r * np.stack([np.cos(th), np.sin(th)], axis=1)


def stroke_polygons(pts, closed, width, cap, join, miter_limit):
    """Polygons whose union is the stroke of a polyline (reference rasteriser only)."""
    hw = width / 2.0
    n = len(pts)
    polys = []
    seg = n if closed else n - 1
    d = []
    for i in range(seg):
        a, b = pts[i], pts[(i + 1) % n]
        v = b - a
        ln = math.hypot(*v)
        d.append(v / ln if ln > 0 else np.array([1.0, 0.0]))
    for i in range(seg):
        a, b = pts[i], pts[(i + 1) % n]
        nn = np.array([-d[i][1], d[i][0]]) * hw
        polys.append(np.array([a + nn, b + nn, b - nn, a - nn]))
    joins = range(n) if closed else range(1, n - 1)
    for i in joins:
        P, d0, d1 = pts[i], d[(i - 1) % seg], d[i % seg]
        if join == 'round':
            polys.append(_disc(P, hw))
            continue
        cross = d0[0] * d1[1] - d0[1] * d1[0]
        if abs(cross) < 1e-12 and float(d0 @ d1) > 0:
            continue
        side = -1.0 if cross > 0 else 1.0  # outer side of the turn
        n0 = np.array([-d0[1], d0[0]]) * side
        n1 = np.array([-d1[1], d1[0]]) * side
        a, b = P + hw * n0, P + hw * n1
        den = 1.0 + float(n0 @ n1)
        if join == 'miter' and den > 1e-9 and 1.0 / math.sqrt(den / 2.0) <= miter_limit:
            polys.append(np.array([P, a, P + hw * (n0 + n1) / den, b]))
        else:
            polys.append(np.array([P, a, b]))
    if not closed:
        for P, dv in ((pts[0], -d[0]), (pts[-1], d[-1])):
            if cap == 'round':
                polys.append(_disc(P, hw))
            elif cap == 'square':
                nn = np.array([-dv[1], dv[0]]) * hw
                polys.append(np.array([P + nn, P + nn + dv * hw, P - nn + dv * hw, P - nn]))
    return polys


def merge_mask(cs, box, ss=SS):
    """Boolean combination of the contours' even-odd fills on an ss grid over `box` (design px)."""
    ox, oy = math.floor(box[0]), math.floor(box[1])
    W, H = int(math.ceil(box[2]) - ox + 1) * ss, int(math.ceil(box[3]) - oy + 1) * ss
    acc = np.zeros((H, W), bool)
    for i, c in enumerate(cs):
        m = np.zeros((H, W), bool)
        _scan(m, c.pts, ox, oy, ss)
        acc = acc | m if (i == 0 or c.mode == 'add') else (acc & ~m if c.mode == 'subtract' else (acc & m if c.mode == 'intersect' else acc ^ m))
    return acc, ox, oy


def merge_contours(cs, ss=SS):
    """Merge Paths: the outlines of the boolean result, traced from the ss mask (tier B: the
    native side uses Skia's path ops, exact). Holes come back as closed contours with mode 'add'."""
    box = bounds(cs)
    acc, ox, oy = merge_mask(cs, (box[0] - 1, box[1] - 1, box[2] + 1, box[3] + 1), ss)
    found, _ = cv2.findContours(acc.astype(np.uint8), cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    out = []
    for f in found:
        if len(f) < 3:
            continue
        ap = cv2.approxPolyDP(f, 0.7, True).reshape(-1, 2).astype(np.float64)
        if len(ap) >= 3:
            out.append(Contour((ap + 0.5) / ss + [ox, oy], True, 'add'))
    return out


def coverage(a, t, progress):
    """[(fill_polygons, stroke_polygons, opacity)] per copy, in design px (the copy's matrix applied).
    Reference rasteriser input: even-odd fills, unioned stroke polygons."""
    g = geometry(a, t, progress)
    st = stroke_of(a)
    res = []
    for A, tv, op in g['copies']:
        fills = [c.pts @ A.T + tv for c in g['fills']]
        strokes = []
        if st is not None:
            wpx = float(st['width']) * math.sqrt(abs(float(np.linalg.det(A))))
            for c in g['strokes']:
                strokes.extend(stroke_polygons(c.pts @ A.T + tv, c.closed, wpx, st['cap'], st['join'], float(st['miterLimit'])))
        res.append((fills, strokes, op))
    return res


def _roi(polys, w, h):
    allp = np.vstack(polys)
    return _grid((allp[:, 0].min() - 1, allp[:, 1].min() - 1, allp[:, 0].max() + 1, allp[:, 1].max() + 1), w, h)


def raster(polys, w, h, ss=SS):
    """Union coverage of polygons (design px) over a w x h frame; float32 0..1, ss x ss samples per
    pixel. The work is limited to the polygons' bounds, so 256 small copies stay cheap."""
    out = np.zeros((h, w), np.float32)
    if not polys:
        return out
    x0, y0, x1, y1 = _roi(polys, w, h)
    if x1 <= x0 or y1 <= y0:
        return out
    m = np.zeros(((y1 - y0) * ss, (x1 - x0) * ss), bool)
    for p in polys:
        _scan(m, p, x0, y0, ss, even_odd=False)
    out[y0:y1, x0:x1] = m.reshape(y1 - y0, ss, x1 - x0, ss).mean(axis=(1, 3))
    return out


def fill_raster(polys, w, h, ss=SS):
    """Even-odd fill of the polygons together (holes cut out), same grid as `raster`."""
    out = np.zeros((h, w), np.float32)
    if not polys:
        return out
    x0, y0, x1, y1 = _roi(polys, w, h)
    if x1 <= x0 or y1 <= y0:
        return out
    par = np.zeros(((y1 - y0) * ss, (x1 - x0) * ss), bool)
    for p in polys:
        _scan(par, p, x0, y0, ss, xor=True)
    out[y0:y1, x0:x1] = par.reshape(y1 - y0, ss, x1 - x0, ss).mean(axis=(1, 3))
    return out


def check_scene(sc):
    """Called by scene_core.load_scene after the motion checks."""
    version = sc.raw.get('version')
    for a in sc.actors:
        if a['type'] == 'path':
            check_actor(a, version)
        elif 'operators' in a:
            raise SceneError(f'{a["id"]}: operators belong to path actors')


def dump_scene(sc, times):
    """The geometry contract (tier A) of every path actor at the given design times: flattened,
    trimmed, dashed, offset geometry and every copy's matrix and opacity. The native mirror writes
    the same layout; test_shapes.py and tst_sceneshapes compare them to 1e-9 (relative). Contours
    that come from Merge Paths are raster-traced in the reference, so only their copies are listed."""
    out = {}
    for t in times:
        row = {}
        for a in sc.actors:
            if a['type'] != 'path':
                continue
            ch = core.channels(a, t)
            g = geometry(a, t, ch['progress'], ch['opacity'])
            ent = {'progress': float(ch['progress']), 'opacity': float(ch['opacity']),
                   'copies': [{'A': [float(x) for x in A.ravel()], 't': [float(x) for x in tv], 'opacity': float(o)}
                              for A, tv, o in g['copies']],
                   'merged': g['merged']}
            if not g['merged']:
                ent['fills'] = [{'closed': c.closed, 'pts': c.pts.tolist()} for c in g['fills']]
                ent['strokes'] = [{'closed': c.closed, 'pts': c.pts.tolist()} for c in g['strokes']]
            row[a['id']] = ent
        out[repr(float(t))] = row
    return out
