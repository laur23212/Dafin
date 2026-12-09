"""Scene Title v2 motion layer: camera, nulls, parenting, seeded noise and motion-blur timing.

Spec: docs/scene-titles.md, part "Camera and motion (v2)". Pure Python + numpy, binary64
throughout, no pixels. The native mirror must produce the same matrices to 1e-9 (relative);
compare.py checks this against tools/scene-ref/motion/golden/matrices.json.

Conventions (all from the spec):
- world = design canvas px, +X right, +Y down, +Z away from the camera; column vectors;
- Mlocal = T(position) · Rz(rotation) · S(scale) · T(-anchor); position defaults to anchor;
- Mworld(child, t) = Mworld(parent, t + offsetFrames / timing.fps) · Mlocal(child, t);
- an actor's plane is z = depthPx in its local space;
- camera: q = Reffᵀ (p − Ceff); screen = principal + f·zoom · q.xy / q.z;
- an actor is hidden when any corner of its rest box has q.z <= nearPlanePx.
"""
from __future__ import annotations

import math

import numpy as np

import scene_core as core
import scene_masks as masks
from scene_core import SceneError

V2_ACTOR_KEYS = ('transform', 'parent', 'parentTimeOffsetFrames', 'depthPx', 'motionBlur', 'masks', 'matte')
MOTION_TYPES = ('camera', 'null')
CAMERA_DEFAULTS = {
    'position': [960.0, 540.0, -1920.0],
    'anchorWorld': [960.0, 540.0, 0.0],
    'rotationDeg': [0.0, 0.0, 0.0],
    'focalLengthPx': 1920.0,
    'zoom': 1.0,
    'principalPointPx': [960.0, 540.0],
    'nearPlanePx': 1.0,
    'nearFadePx': 0.0,
}
SHAKE_DEFAULTS = {'seed': 1, 'rateHz': 7.0, 'positionAmp': [0.0, 0.0, 0.0], 'rotationAmpDeg': [0.0, 0.0, 0.0]}
BLUR_DEFAULTS = {'enabled': False, 'shutterAngleDeg': 180.0, 'shutterPhaseDeg': 0.0, 'samples': 8}
IDENTITY_TOL = 1e-12
M32 = 0xFFFFFFFF


# ----------------------------------------------------------------------------------------------
# Seeded noise (spec section "Deterministic shake / wiggle"). Unsigned 32-bit hash, binary64 mix.

def hash01(seed: int, channel: int, k: int) -> float:
    x = (int(seed) & M32) ^ (((int(channel) + 1) * 0x9E3779B9) & M32) ^ (((int(k) & M32) * 0x85EBCA6B) & M32)
    x &= M32
    x ^= x >> 16
    x = (x * 0x7FEB352D) & M32
    x ^= x >> 15
    x = (x * 0x846CA68B) & M32
    x ^= x >> 16
    return x / 4294967295.0


def noise(t_seconds: float, rate_hz: float, seed: int, channel: int) -> float:
    q = float(t_seconds) * float(rate_hz)
    k = math.floor(q)
    u = q - k
    s = u * u * (3.0 - 2.0 * u)
    return 2.0 * (hash01(seed, channel, k) * (1.0 - s) + hash01(seed, channel, k + 1) * s) - 1.0


# ----------------------------------------------------------------------------------------------
# Animated values: a constant, or {"keys": [{"t": s, "v": value, "ease": name}, ...]}.
# The ease of key i shapes the segment from key i to key i+1 (default smoothstep). Before the
# first key and after the last the value holds. Arrays interpolate per component.

def _is_track(v):
    return isinstance(v, dict) and 'keys' in v


def check_track(v, where):
    if not _is_track(v):
        return
    keys = v['keys']
    if not isinstance(keys, list) or not keys:
        raise SceneError(f'{where}: "keys" must be a non-empty list')
    last = -math.inf
    for k in keys:
        if 't' not in k or 'v' not in k:
            raise SceneError(f'{where}: every key needs "t" and "v"')
        if not float(k['t']) > last:
            raise SceneError(f'{where}: key times must increase strictly')
        last = float(k['t'])
        core.ease_fn(k.get('ease'))  # unknown ease names are errors


def value(v, t):
    if hasattr(v, 'fx_at'):  # a property with motion modifiers (scene_fx.FxTrack)
        return v.fx_at(t)
    if not _is_track(v):
        return v
    keys = v['keys']
    if t <= float(keys[0]['t']):
        return keys[0]['v']
    for a, b in zip(keys, keys[1:]):
        t0, t1 = float(a['t']), float(b['t'])
        if t < t1:
            e = core.ease_fn(a.get('ease'))((t - t0) / (t1 - t0))
            if isinstance(a['v'], list):
                return [float(x) + (float(y) - float(x)) * e for x, y in zip(a['v'], b['v'])]
            return float(a['v']) + (float(b['v']) - float(a['v'])) * e
    return keys[-1]['v']


def _vec3(v, z=0.0):
    v = [float(x) for x in v]
    if len(v) == 2:
        return v + [float(z)]
    if len(v) == 3:
        return v
    raise SceneError(f'expected [x, y] or [x, y, z], got {v!r}')


# ----------------------------------------------------------------------------------------------
# Matrices (4x4, column vectors).

def T(v):
    m = np.eye(4)
    m[:3, 3] = v
    return m


def S(sx, sy, sz):
    return np.diag([float(sx), float(sy), float(sz), 1.0])


def rx(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]], dtype=np.float64)


def ry(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]], dtype=np.float64)


def rz(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], dtype=np.float64)


def rz4(deg):
    m = np.eye(4)
    m[:3, :3] = rz(deg)
    return m


# ----------------------------------------------------------------------------------------------
# Scene checks (called by scene_core.load_scene for version 2 files).

def uses_motion(sc) -> bool:
    if sc.raw.get('motionBlur') or sc.raw.get('motionFx'):
        return True
    return any(a['type'] in MOTION_TYPES or any(k in a for k in V2_ACTOR_KEYS) for a in sc.actors)


def check_scene(sc):
    """Refuses what the spec refuses. Returns nothing; raises SceneError."""
    version = sc.raw.get('version')
    by_id = {a['id']: a for a in sc.actors}
    cams = [a for a in sc.actors if a['type'] == 'camera']
    if version == 1 and sc.raw.get('motionFx'):
        raise SceneError('motionFx needs "version": 2')
    if version == 1 and uses_motion(sc):
        raise SceneError('camera, null, transform, parent, depthPx, motionBlur, masks and matte need "version": 2')
    if not uses_motion(sc):
        return
    if sc.profile != 'sprite2x':
        raise SceneError(f'the v2 motion layer is only defined for the sprite2x profile, not {sc.profile}')
    if len(cams) > 1:
        raise SceneError('v2 allows at most one camera per scene')
    for a in sc.actors:
        top = a.get('_parent') is None
        if not top and any(k in a for k in V2_ACTOR_KEYS):
            raise SceneError(f'{a["id"]}: transform/parent/depthPx/motionBlur/masks/matte belong on top-level actors only '
                             '(children of a group follow their group)')
        if a['type'] in MOTION_TYPES:
            if not top:
                raise SceneError(f'{a["id"]}: a {a["type"]} cannot sit inside a group')
            if 'in' in a or 'out' in a:
                raise SceneError(f'{a["id"]}: a {a["type"]} has no in/out; animate it with keys')
        tr = a.get('transform', {})
        for k, v in tr.items():
            check_track(v, f'{a["id"]}.transform.{k}')
        check_track(a.get('depthPx', 0), f'{a["id"]}.depthPx')
        if a['type'] != 'camera':
            for k in ('rotationDeg',):
                v = tr.get(k, 0)
                vals = [kk['v'] for kk in v['keys']] if _is_track(v) else [v]
                if any(isinstance(x, (list, tuple)) for x in vals):
                    raise SceneError(f'{a["id"]}: v2 actors rotate only around Z; rotationDeg is one number')
        p = a.get('parent')
        if p is not None:
            if a['type'] == 'camera':
                raise SceneError(f'{a["id"]}: the camera cannot have a parent in v2')
            if p not in by_id:
                raise SceneError(f'{a["id"]}: parent {p!r} does not exist')
            tgt = by_id[p]
            if tgt['type'] == 'camera':
                raise SceneError(f'{a["id"]}: the camera cannot be a parent')
            if tgt.get('_parent') is not None:
                raise SceneError(f'{a["id"]}: parent {p!r} sits inside a group; parent to the group instead')
    for a in sc.actors:
        masks.check_actor(a, by_id)
    masks.check_cycles(sc, by_id)
    for a in sc.actors:  # cycles
        seen, cur = set(), a
        while cur.get('parent') is not None:
            if cur['id'] in seen:
                raise SceneError(f'{a["id"]}: parent cycle')
            seen.add(cur['id'])
            cur = by_id[cur['parent']]
    for c in cams:
        if c.get('active', True) is not True:
            raise SceneError(f'{c["id"]}: the scene camera must be active (v2 has exactly one camera or none)')
        for k, v in c.items():
            if k in CAMERA_DEFAULTS:
                check_track(v, f'{c["id"]}.{k}')
        for t in _key_times(c):
            _camera_basis(c, t, None)  # coincident position/anchor, bad zoom, bad focal length
    mb = sc.raw.get('motionBlur')
    if mb:
        b = blur_settings(sc)
        if not 0 <= b['shutterAngleDeg'] <= 360:
            raise SceneError('motionBlur.shutterAngleDeg must be in [0, 360]')
        if not -180 <= b['shutterPhaseDeg'] <= 180:
            raise SceneError('motionBlur.shutterPhaseDeg must be in [-180, 180]')
        if int(b['samples']) != b['samples'] or not 1 <= b['samples'] <= 64:
            raise SceneError('motionBlur.samples must be an integer 1..64')
    import scene_fx  # motion expressions: replaces the targeted properties by modified tracks
    scene_fx.apply(sc, by_id)


def _key_times(a):
    """Every key time of an actor's tracks (its own fields, its transform and its depth), with 0."""
    ts = {0.0}
    for v in [*a.values(), *a.get('transform', {}).values()]:
        if _is_track(v):
            ts.update(float(x['t']) for x in v['keys'])
    ts.update(masks.key_times(a))
    return sorted(ts)


# ----------------------------------------------------------------------------------------------
# Transforms

def local_matrix(a, t):
    tr = a.get('transform', {})
    anchor = _vec3(value(tr.get('anchor', [0, 0, 0]), t))
    position = _vec3(value(tr['position'], t)) if 'position' in tr else anchor
    rot = float(value(tr.get('rotationDeg', 0), t))
    sc = value(tr.get('scale', 1), t)
    if isinstance(sc, (int, float)):
        s = (float(sc), float(sc), 1.0)
    else:
        s = tuple(_vec3(sc, 1.0))
    return T(position) @ rz4(rot) @ S(*s) @ T([-x for x in anchor])


def local_opacity(a, t):
    return float(value(a.get('transform', {}).get('opacity', 1), t))


def world(sc, a, t, by_id=None):
    """(Mworld, inherited opacity) of a top-level actor at design time t."""
    by_id = by_id or {x['id']: x for x in sc.actors}
    m = local_matrix(a, t)
    op = local_opacity(a, t)
    cur, tc = a, t
    while cur.get('parent') is not None:
        tc = tc + float(cur.get('parentTimeOffsetFrames', 0)) / sc.design_fps
        cur = by_id[cur['parent']]
        m = local_matrix(cur, tc) @ m
        op *= local_opacity(cur, tc)
    return m, max(0.0, min(1.0, op))


# ----------------------------------------------------------------------------------------------
# Camera

def camera(sc):
    cams = [a for a in sc.actors if a['type'] == 'camera']
    return cams[0] if cams else None


def _camera_basis(cam, t, t_shake):
    g = lambda k: value(cam.get(k, CAMERA_DEFAULTS[k]), t)  # noqa: E731
    pos = np.array(_vec3(g('position')))
    aim = np.array(_vec3(g('anchorWorld')))
    pitch, yaw, roll = (float(x) for x in _vec3(g('rotationDeg')))
    f, zoom = float(g('focalLengthPx')), float(g('zoom'))
    if not f > 0 or not zoom > 0:
        raise SceneError(f'{cam["id"]}: focalLengthPx and zoom must be > 0')
    d = aim - pos
    n = math.sqrt(float(d @ d))
    if n < 1e-9:
        raise SceneError(f'{cam["id"]}: position and anchorWorld coincide')
    F = d / n
    up = np.array([0.0, 1.0, 0.0])
    if abs(abs(float(F @ up)) - 1.0) < 1e-12:
        up = np.array([0.0, 0.0, 1.0])
    R = np.cross(up, F)
    R = R / math.sqrt(float(R @ R))
    D = np.cross(F, R)
    rlook = np.column_stack([R, D, F])
    rcam = rlook @ rz(roll) @ ry(yaw) @ rx(pitch)
    ceff, reff = pos, rcam
    sh = {**SHAKE_DEFAULTS, **cam.get('shake', {})}
    if t_shake is not None and (any(sh['positionAmp']) or any(sh['rotationAmpDeg'])):
        seed, rate = int(sh['seed']), float(sh['rateHz'])
        sp = np.array([float(sh['positionAmp'][c]) * noise(t_shake, rate, seed, c) for c in range(3)])
        sr = [float(sh['rotationAmpDeg'][c]) * noise(t_shake, rate, seed, 3 + c) for c in range(3)]
        ceff = pos + rcam @ sp
        reff = rcam @ rz(sr[2]) @ ry(sr[1]) @ rx(sr[0])
    pp = [float(x) for x in g('principalPointPx')]
    return ceff, reff, f * zoom, pp, float(g('nearPlanePx')), float(g('nearFadePx'))


def projection(sc, a, t_design, t_shake, rest_box, by_id=None):
    """Returns (H, opacity factor) for a top-level actor, or (None, 0) when it is hidden.

    H (3x3, binary64, not normalised) maps the actor's local canvas point (x, y, 1) to screen
    homogeneous coordinates. Pixel convention: pixel i spans [i, i+1) (Skia's)."""
    m, op = world(sc, a, t_design, by_id)
    depth = float(value(a.get('depthPx', 0), t_design))
    # (x, y, 1) -> world point (homogeneous 4-vector): columns x, y and (z = depth, w = 1)
    E = np.array([[1, 0, 0], [0, 1, 0], [0, 0, depth], [0, 0, 1]], dtype=np.float64)
    W = m @ E  # 4x3
    cam = camera(sc)
    if cam is None:  # orthographic: z is ignored
        H = np.array([W[0], W[1], [0.0, 0.0, 1.0]])
        return H, op
    C, Rm, fz, pp, near, fade = _camera_basis(cam, t_design, t_shake)
    # q = Rᵀ (P − C) for P = W·(x, y, 1): affine in (x, y) -> 3x3
    Q = Rm.T @ (W[:3] - np.outer(C, W[3]))
    K = np.array([[fz, 0, pp[0]], [0, fz, pp[1]], [0, 0, 1]], dtype=np.float64)
    H = K @ Q
    x0, y0, x1, y1 = rest_box
    zmin = min(float(Q[2] @ np.array([x, y, 1.0])) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)))
    if zmin <= near:
        return None, 0.0
    if fade > 0:
        op *= min(1.0, (zmin - near) / fade)
    return H, op


def is_identity(H) -> bool:
    if H is None or abs(H[2, 2]) < 1e-300:
        return False
    return bool(np.all(np.abs(H / H[2, 2] - np.eye(3)) <= IDENTITY_TOL))


# ----------------------------------------------------------------------------------------------
# Motion blur timing

def blur_settings(sc):
    return {**BLUR_DEFAULTS, **(sc.raw.get('motionBlur') or {})}


def sample_offsets(sc, fps, mode='final'):
    """Offsets (seconds) of the sub-frame samples around the frame time, in sample order.

    mode: 'final' (the scene's samples), 'off' (one sample, no offset), or an integer N."""
    b = blur_settings(sc)
    if mode == 'off' or not b['enabled']:
        return [0.0]
    n = int(b['samples']) if mode == 'final' else int(mode)
    T_exp = (float(b['shutterAngleDeg']) / 360.0) / fps
    phase = float(b['shutterPhaseDeg']) / (360.0 * fps)
    if n <= 1:
        return [phase]
    return [phase + (((i + 0.5) / n) - 0.5) * T_exp for i in range(n)]
