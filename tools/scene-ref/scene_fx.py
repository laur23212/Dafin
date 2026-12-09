"""Scene Title v2 motion expressions: wiggle, loop, link, time offset and a small expression whitelist.

Spec: docs/scene-titles.md, part "Motion expressions (v2)" (M10). Pure Python, binary64, no pixels.
The native mirror (src/core/scene/SceneFx.cpp) must give the same numbers to 1e-9 (relative);
compare.py fx checks it against tools/scene-ref/fx/golden/values.json.

A scene lists its modifiers in the top-level array "motionFx". Each item targets one animated property
("<actorId>.transform.position", "camera.zoom", "title.depthPx", optionally ".x/.y/.z" for one component):

    {"id": "w1", "type": "wiggle",     "target": "title.transform.position", "freqHz": 2, "amp": [6, 4], "seed": 3}
    {"id": "l1", "type": "loop",       "target": "bar.transform.rotationDeg", "mode": "pingpong"}
    {"id": "k1", "type": "link",       "target": "title.transform.opacity", "source": "bar.transform.opacity", "scale": 0.5}
    {"id": "t1", "type": "timeOffset", "target": "subtitle.transform.position", "seconds": 0.2}
    {"id": "e1", "type": "expr",       "target": "plate.transform.scale", "expr": "value + 0.05 * sin(time * 4)"}

Evaluation order of one property at design time t (spec: keyframes -> expression -> constraints ->
parenting/projection):
  1. time stage: timeOffset (keys are read at t + seconds), then loop (that time is folded into the keys);
  2. the keyframes (or the constant) at that time;
  3. value stage, in list order: wiggle, link, expr;
  4. constraints: every result must be finite, and the camera checks (zoom, focal length > 0, position != anchor)
     run on the resolved values;
  5. parenting and projection read the resolved values (scene_motion.local_matrix and friends).

There is no scripting and no eval: an expression is parsed to a whitelist AST (numbers, time, value, index,
+ - * / and unary minus, min, max, clamp, lerp, mapRange, sin, cos, noise, prop). It is written either as
a string (the v1 expression grammar, a subset of it) or as the same AST in JSON.
"""
from __future__ import annotations

import math
import re

import scene_core as core
import scene_motion as sm
from scene_core import SceneError

FX_TYPES = ('wiggle', 'loop', 'link', 'timeOffset', 'expr')
TIME_STAGE = ('timeOffset', 'loop')
COMMON_KEYS = {'id', 'target', 'type', 'enabled'}
ITEM_KEYS = {
    'wiggle': COMMON_KEYS | {'freqHz', 'amp', 'seed'},
    'loop': COMMON_KEYS | {'mode'},
    'link': COMMON_KEYS | {'source', 'scale', 'offset', 'mode'},
    'timeOffset': COMMON_KEYS | {'seconds'},
    'expr': COMMON_KEYS | {'expr'},
}
LOOP_MODES = ('cycle', 'pingpong', 'offset')
LINK_MODES = ('replace', 'add')
MAX_ITEMS = 64
MAX_PER_TARGET = 8
MAX_EXPR_CHARS = 400
MAX_EXPR_DEPTH = 24
MAX_FREQ_HZ = 120.0
TRANSFORM_KEYS = ('anchor', 'position', 'rotationDeg', 'scale', 'opacity')
TRANSFORM_DEFAULTS = {'anchor': [0.0, 0.0, 0.0], 'rotationDeg': 0.0, 'scale': 1.0, 'opacity': 1.0}
ID_RE = re.compile(r'[A-Za-z0-9_.\-]{1,64}')
M32 = 0xFFFFFFFF


class _NonFinite(Exception):
    def __init__(self, what):
        super().__init__(what)
        self.what = what


# ----------------------------------------------------------------------------------------------
# Expressions: parse to a whitelist AST, evaluate in binary64.
# AST nodes: ('num', x) ('var', name) ('neg', a) ('bin', op, a, b) ('call', name, [args]) ('prop', path)

VARS = ('time', 'value', 'index')
FUNCS = {  # name -> (min args, max args)
    'min': (2, 8), 'max': (2, 8), 'clamp': (3, 3), 'lerp': (3, 3), 'mapRange': (5, 5),
    'sin': (1, 1), 'cos': (1, 1), 'noise': (4, 4),
}
_TOKEN = re.compile(r'\s*(?:(\d+\.?\d*(?:[eE][+-]?\d+)?|\.\d+(?:[eE][+-]?\d+)?)|([A-Za-z_][A-Za-z0-9_]*)|"([^"\\]*)"|(.))')


def _tokens(src):
    out, pos = [], 0
    src = src.rstrip()
    while pos < len(src):
        m = _TOKEN.match(src, pos)
        if not m:
            break
        pos = m.end()
        if m.group(1) is not None:
            out.append(('num', float(m.group(1))))
        elif m.group(2) is not None:
            out.append(('name', m.group(2)))
        elif m.group(3) is not None:
            out.append(('str', m.group(3)))
        else:
            out.append(('op', m.group(4)))
    return out


def parse_expr(src, where='expr'):
    if not isinstance(src, str):
        raise SceneError(f'{where}: an expression is a string')
    if len(src) > MAX_EXPR_CHARS:
        raise SceneError(f'{where}: an expression is at most {MAX_EXPR_CHARS} characters')
    toks = _tokens(src)
    if not toks:
        raise SceneError(f'{where}: the expression is empty')
    pos = [0]

    def peek():
        return toks[pos[0]] if pos[0] < len(toks) else ('end', None)

    def take():
        t = peek()
        pos[0] += 1
        return t

    def want_op(c):
        t = take()
        if t != ('op', c):
            raise SceneError(f'{where}: expected {c!r} in {src!r}')

    def additive(d):
        a = term(d)
        while peek() in (('op', '+'), ('op', '-')):
            op = take()[1]
            a = ('bin', op, a, term(d))
        return a

    def term(d):
        a = unary(d)
        while peek() in (('op', '*'), ('op', '/')):
            op = take()[1]
            a = ('bin', op, a, unary(d))
        return a

    def unary(d):
        if d > MAX_EXPR_DEPTH:
            raise SceneError(f'{where}: the expression is nested too deeply')
        if peek() == ('op', '-'):
            take()
            return ('neg', unary(d + 1))
        if peek() == ('op', '+'):
            take()
            return unary(d + 1)
        return primary(d + 1)

    def primary(d):
        kind, v = take()
        if kind == 'num':
            return ('num', v)
        if kind == 'op' and v == '(':
            a = additive(d + 1)
            want_op(')')
            return a
        if kind == 'name':
            if peek() == ('op', '('):
                take()
                args = []
                if peek() != ('op', ')'):
                    while True:
                        if peek()[0] == 'str':
                            args.append(('str', take()[1]))
                        else:
                            args.append(additive(d + 1))
                        if peek() == ('op', ','):
                            take()
                            continue
                        break
                want_op(')')
                return _call(v, args, where, src)
            if v in VARS:
                return ('var', v)
            raise SceneError(f'{where}: unknown name {v!r} in {src!r} (use time, value, index or prop("path"))')
        raise SceneError(f'{where}: unexpected {v!r} in {src!r}' if kind != 'end' else f'{where}: the expression ends too early: {src!r}')

    ast = additive(0)
    if pos[0] != len(toks):
        raise SceneError(f'{where}: unexpected {toks[pos[0]][1]!r} in {src!r}')
    return ast


def _call(name, args, where, src):
    if name == 'prop':
        if len(args) != 1 or args[0][0] != 'str':
            raise SceneError(f'{where}: prop() takes one quoted property path, e.g. prop("rig.transform.rotationDeg")')
        return ('prop', args[0][1])
    if name not in FUNCS:
        raise SceneError(f'{where}: {name!r} is not an allowed function (min, max, clamp, lerp, mapRange, sin, cos, noise, prop)')
    lo, hi = FUNCS[name]
    if not lo <= len(args) <= hi:
        raise SceneError(f'{where}: {name}() takes {lo if lo == hi else f"{lo} to {hi}"} arguments, not {len(args)}')
    if any(a[0] == 'str' for a in args):
        raise SceneError(f'{where}: {name}() takes numbers, not text')
    return ('call', name, args)


def ast_to_json(a):
    k = a[0]
    if k == 'num':
        return a[1]
    if k == 'var':
        return {'var': a[1]}
    if k == 'neg':
        return {'op': 'neg', 'args': [ast_to_json(a[1])]}
    if k == 'bin':
        return {'op': a[1], 'args': [ast_to_json(a[2]), ast_to_json(a[3])]}
    if k == 'prop':
        return {'prop': a[1]}
    return {'fn': a[1], 'args': [ast_to_json(x) for x in a[2]]}


def ast_from_json(j, where='expr', depth=0):
    if depth > MAX_EXPR_DEPTH:
        raise SceneError(f'{where}: the expression is nested too deeply')
    if isinstance(j, bool):
        raise SceneError(f'{where}: a number, not true/false')
    if isinstance(j, (int, float)):
        return ('num', float(j))
    if not isinstance(j, dict):
        raise SceneError(f'{where}: an expression node is a number or an object')
    keys = set(j)
    if keys == {'var'} and j['var'] in VARS:
        return ('var', j['var'])
    if keys == {'prop'} and isinstance(j['prop'], str):
        return ('prop', j['prop'])
    if keys == {'op', 'args'} and isinstance(j['args'], list):
        args = [ast_from_json(x, where, depth + 1) for x in j['args']]
        if j['op'] == 'neg' and len(args) == 1:
            return ('neg', args[0])
        if j['op'] in ('+', '-', '*', '/') and len(args) == 2:
            return ('bin', j['op'], args[0], args[1])
    if keys == {'fn', 'args'} and isinstance(j['fn'], str) and isinstance(j['args'], list):
        args = [ast_from_json(x, where, depth + 1) for x in j['args']]
        return _call(j['fn'], args, where, 'JSON')
    raise SceneError(f'{where}: not an allowed expression node')


def ast_props(a, out=None):
    out = [] if out is None else out
    if a[0] == 'prop':
        out.append(a[1])
    elif a[0] == 'neg':
        ast_props(a[1], out)
    elif a[0] == 'bin':
        ast_props(a[2], out)
        ast_props(a[3], out)
    elif a[0] == 'call':
        for x in a[2]:
            ast_props(x, out)
    return out


def _fin(x):
    if not math.isfinite(x):
        raise _NonFinite('a non-finite number')
    return x


def eval_ast(a, env, prop):
    """`env`: time, value, index. `prop(path)` returns a float. Raises _NonFinite for inf or nan."""
    k = a[0]
    if k == 'num':
        return a[1]
    if k == 'var':
        return env[a[1]]
    if k == 'neg':
        return -eval_ast(a[1], env, prop)
    if k == 'prop':
        return prop(a[1])
    if k == 'bin':
        x, y = eval_ast(a[2], env, prop), eval_ast(a[3], env, prop)
        if a[1] == '+':
            return _fin(x + y)
        if a[1] == '-':
            return _fin(x - y)
        if a[1] == '*':
            return _fin(x * y)
        if y == 0.0:
            raise _NonFinite('a division by zero')
        return _fin(x / y)
    name, args = a[1], [eval_ast(x, env, prop) for x in a[2]]
    if name == 'min':
        r = args[0]
        for v in args[1:]:
            r = v if v < r else r
        return r
    if name == 'max':
        r = args[0]
        for v in args[1:]:
            r = v if v > r else r
        return r
    if name == 'clamp':
        x, lo, hi = args
        x = lo if x < lo else x
        return hi if x > hi else x
    if name == 'lerp':
        return _fin(args[0] + (args[1] - args[0]) * args[2])
    if name == 'mapRange':
        x, i0, i1, o0, o1 = args
        if i1 == i0:
            raise _NonFinite('mapRange with an empty input range')
        return _fin(o0 + (o1 - o0) * ((x - i0) / (i1 - i0)))
    if name in ('sin', 'cos'):
        if not math.isfinite(args[0]):
            raise _NonFinite('sin/cos of a non-finite number')
        return math.sin(args[0]) if name == 'sin' else math.cos(args[0])
    rate, seed, ch = args[1], args[2], args[3]  # noise(time, rateHz, seed, channel)
    if not (math.isfinite(args[0]) and math.isfinite(rate) and math.isfinite(seed) and math.isfinite(ch)):
        raise _NonFinite('noise of a non-finite number')
    return sm.noise(args[0], rate, int(math.floor(seed)) & M32, int(math.floor(ch)))


# ----------------------------------------------------------------------------------------------
# Properties

class Prop:
    """One addressable property of a top-level actor or the camera."""

    def __init__(self, actor, where, key, comp, path):
        self.actor, self.where, self.key, self.comp, self.path = actor, where, key, comp, path

    @property
    def base_path(self):
        return f'{self.actor["id"]}.{"transform." if self.where == "transform" else ""}{self.key}'

    def container(self):
        if self.where == 'transform':
            return self.actor.setdefault('transform', {})
        return self.actor

    def default(self):
        if self.actor['type'] == 'camera':
            d = sm.CAMERA_DEFAULTS[self.key]
        elif self.where == 'transform':
            if self.key == 'position':
                return None  # = the anchor
            d = TRANSFORM_DEFAULTS[self.key]
        else:
            d = 0.0
        return list(d) if isinstance(d, list) else d

    def stored(self):
        c = self.container()
        return c.get(self.key) if self.key in c else None

    def read(self, t, comp=None):
        """The resolved local value at t: a float, or a list of floats."""
        v = self.stored()
        if v is None:
            if self.key == 'position' and self.where == 'transform':
                v = self.actor.get('transform', {}).get('anchor', TRANSFORM_DEFAULTS['anchor'])
            else:
                v = self.default()
        r = norm(sm.value(v, t))
        c = self.comp if comp is None else comp
        if c is not None:
            if not isinstance(r, list):
                return r
            return r[c]
        return r


def norm(v):
    if isinstance(v, (list, tuple)):
        return [float(x) for x in v]
    return float(v)


def _props_of(actor):
    if actor['type'] == 'camera':
        return {k: ('actor', k) for k in sm.CAMERA_DEFAULTS}
    p = {k: ('transform', k) for k in TRANSFORM_KEYS}
    p['depthPx'] = ('actor', 'depthPx')
    return p


def resolve_path(by_id, path, where, allow_comp=True):
    if not isinstance(path, str) or not path:
        raise SceneError(f'{where}: a property path is a non-empty string')
    actor = None
    for aid in sorted(by_id, key=len, reverse=True):
        if path.startswith(aid + '.'):
            actor, rest = by_id[aid], path[len(aid) + 1:]
            break
    if actor is None:
        raise SceneError(f'{where}: {path!r} must start with the id of an actor and a dot')
    if actor.get('_parent') is not None:
        raise SceneError(f'{where}: {path!r}: only top-level actors have motion properties')
    comp = None
    m = re.fullmatch(r'(.+)\.([xyz])', rest)
    if m:
        rest, comp = m.group(1), 'xyz'.index(m.group(2))
        if not allow_comp:
            raise SceneError(f'{where}: {path!r}: a component (.x .y .z) is not allowed here')
    props = _props_of(actor)
    where_key = rest[len('transform.'):] if rest.startswith('transform.') else rest
    if rest.startswith('transform.'):
        if ('transform', where_key) not in props.values():
            raise SceneError(f'{where}: {path!r}: {actor["id"]} has no property {rest!r}')
        return Prop(actor, 'transform', where_key, comp, path)
    if props.get(rest) is None or props[rest][0] != 'actor':
        raise SceneError(f'{where}: {path!r}: {actor["id"]} has no property {rest!r}')
    return Prop(actor, 'actor', rest, comp, path)


# ----------------------------------------------------------------------------------------------
# The evaluated property

class FxTrack(dict):
    """A property with modifiers. A dict {"keys": [...]} so the rest of scene_motion reads it as a track
    (key times, checks); value() calls fx_at()."""

    def __init__(self, prop, base):
        keys = base['keys'] if isinstance(base, dict) and 'keys' in base else [{'t': 0.0, 'v': base}]
        super().__init__(keys=keys)
        self.prop, self.base, self.items = prop, base, []
        self.hits = 0  # evaluations that fell back to the plain keyframe value (non-finite result)
        self.keyed = isinstance(base, dict) and 'keys' in base

    def _base_at(self, t):
        return norm(sm.value(self.base, t))

    def _time(self, t):
        for it in self.items:
            if it['type'] == 'timeOffset' and it['enabled']:
                t = t + it['seconds']
        loop = next((it for it in self.items if it['type'] == 'loop' and it['enabled']), None)
        extra = None
        if loop is not None:
            keys = self.base['keys']
            t0, t1 = float(keys[0]['t']), float(keys[-1]['t'])
            length = t1 - t0
            if t > t0:
                d = t - t0
                n = math.floor(d / length)
                if loop['mode'] == 'pingpong':
                    m = d - 2.0 * length * math.floor(d / (2.0 * length))
                    t = t0 + (m if m <= length else 2.0 * length - m)
                else:
                    t = t0 + (d - length * n)
                    if loop['mode'] == 'offset' and n > 0:
                        extra = n
        return t, extra

    def eval(self, t, strict):
        tt, extra = self._time(t)
        v = self._base_at(tt)
        if extra is not None:
            first, last = self._base_at(float(self.base['keys'][0]['t'])), self._base_at(float(self.base['keys'][-1]['t']))
            if isinstance(v, list):
                v = [a + extra * (z - f) for a, f, z in zip(v, first, last)]
            else:
                v = v + extra * (last - first)
        n = len(v) if isinstance(v, list) else 1
        vs = list(v) if isinstance(v, list) else [v]
        for it in self.items:
            if it['type'] in TIME_STAGE or not it['enabled']:
                continue
            comps = range(n) if it['comp'] is None else [it['comp']]
            if it['type'] == 'wiggle':
                for c in comps:
                    amp = it['amp'][c] if isinstance(it['amp'], list) else it['amp']
                    vs[c] = vs[c] + amp * sm.noise(t, it['freqHz'], it['seed'], c)
            elif it['type'] == 'link':
                src = it['_src'].read(t, it['_srcComp'])
                for c in comps:
                    s = src[c] if isinstance(src, list) else src
                    lin = s * it['scale'] + it['offset']
                    vs[c] = lin if it['mode'] == 'replace' else vs[c] + lin
            else:  # expr
                for c in comps:
                    env = {'time': t, 'value': vs[c], 'index': float(c)}
                    vs[c] = eval_ast(it['_ast'], env, lambda p, it=it: self.graph_prop(p, t))
            if not all(math.isfinite(x) for x in vs):
                raise _NonFinite(f'{it["type"]} {it["id"]}')
        return vs if isinstance(v, list) else vs[0]

    def graph_prop(self, path, t):
        r = self.graph[path].read(t)
        if isinstance(r, list):
            raise _NonFinite(f'prop({path!r}) is a vector')
        return r

    def fx_at(self, t):
        try:
            return self.eval(t, False)
        except (_NonFinite, ZeroDivisionError, OverflowError, ValueError):
            self.hits += 1
            return self._base_at(t)


# ----------------------------------------------------------------------------------------------
# Loading and checks (called by scene_motion.check_scene for version 2 files)

def uses_fx(sc):
    return bool(sc.raw.get('motionFx'))


def _num(v, where, lo=None, hi=None, rng=None):
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
        raise SceneError(f'{where}: must be a finite number')
    if (lo is not None and v < lo) or (hi is not None and v > hi):
        raise SceneError(f'{where}: must be {rng}')
    return float(v)


def parse_items(sc, by_id):
    raw = sc.raw.get('motionFx', [])
    if not isinstance(raw, list) or len(raw) > MAX_ITEMS:
        raise SceneError(f'motionFx: a list of at most {MAX_ITEMS} items')
    items, seen = [], set()
    for i, r in enumerate(raw):
        w = f'motionFx[{i}]'
        if not isinstance(r, dict):
            raise SceneError(f'{w}: must be an object')
        typ = r.get('type')
        if typ not in FX_TYPES:
            raise SceneError(f'{w}: type must be one of {", ".join(FX_TYPES)}')
        for k in r:
            if k not in ITEM_KEYS[typ]:
                raise SceneError(f'{w}: unknown key {k!r} for a {typ}')
        iid = r.get('id')
        if not isinstance(iid, str) or not ID_RE.fullmatch(iid):
            raise SceneError(f'{w}: "id" is required (letters, digits, - _ ., at most 64)')
        if iid in seen:
            raise SceneError(f'{w}: duplicate motionFx id {iid!r}')
        seen.add(iid)
        w = f'motionFx[{i}] ({iid})'
        enabled = r.get('enabled', True)
        if not isinstance(enabled, bool):
            raise SceneError(f'{w}.enabled: must be true or false')
        prop = resolve_path(by_id, r.get('target'), f'{w}.target')
        it = {'id': iid, 'type': typ, 'enabled': enabled, 'prop': prop, 'comp': prop.comp, 'target': r['target']}
        if typ == 'wiggle':
            it['freqHz'] = _num(r.get('freqHz', 2.0), f'{w}.freqHz', 1e-6, MAX_FREQ_HZ, 'above 0 and at most 120')
            seed = r.get('seed', 1)
            if isinstance(seed, bool) or not isinstance(seed, int) or not 0 <= seed <= M32:
                raise SceneError(f'{w}.seed: an integer in [0, 4294967295]')
            it['seed'] = seed
            if 'amp' not in r:
                raise SceneError(f'{w}: a wiggle needs "amp"')
            amp = r['amp']
            if isinstance(amp, list):
                if not 1 <= len(amp) <= 3:
                    raise SceneError(f'{w}.amp: a number or a list of 1 to 3 numbers')
                it['amp'] = [_num(x, f'{w}.amp', -1e6, 1e6, 'at most 1000000 in size') for x in amp]
            else:
                it['amp'] = _num(amp, f'{w}.amp', -1e6, 1e6, 'at most 1000000 in size')
        elif typ == 'loop':
            it['mode'] = r.get('mode', 'cycle')
            if it['mode'] not in LOOP_MODES:
                raise SceneError(f'{w}.mode: must be one of {", ".join(LOOP_MODES)}')
            if prop.comp is not None:
                raise SceneError(f'{w}: a loop applies to the whole property, not one component')
        elif typ == 'timeOffset':
            if 'seconds' not in r:
                raise SceneError(f'{w}: a timeOffset needs "seconds"')
            it['seconds'] = _num(r['seconds'], f'{w}.seconds', -3600.0, 3600.0, 'at most 3600 in size')
            if prop.comp is not None:
                raise SceneError(f'{w}: a timeOffset applies to the whole property, not one component')
        elif typ == 'link':
            if 'source' not in r:
                raise SceneError(f'{w}: a link needs "source"')
            it['_src'] = resolve_path(by_id, r['source'], f'{w}.source')
            it['_srcComp'] = it['_src'].comp
            it['source'] = r['source']
            it['scale'] = _num(r.get('scale', 1.0), f'{w}.scale', -1e6, 1e6, 'at most 1000000 in size')
            it['offset'] = _num(r.get('offset', 0.0), f'{w}.offset', -1e6, 1e6, 'at most 1000000 in size')
            it['mode'] = r.get('mode', 'replace')
            if it['mode'] not in LINK_MODES:
                raise SceneError(f'{w}.mode: must be one of {", ".join(LINK_MODES)}')
        else:
            if 'expr' not in r:
                raise SceneError(f'{w}: an expr needs "expr"')
            e = r['expr']
            it['_ast'] = parse_expr(e, f'{w}.expr') if isinstance(e, str) else ast_from_json(e, f'{w}.expr')
            it['expr'] = e
            for p in ast_props(it['_ast']):
                pp = resolve_path(by_id, p, f'{w}.expr prop({p!r})')
                it.setdefault('_refs', []).append(pp)
        items.append(it)
    return items


def _dims(prop):
    v = prop.stored()
    if v is None:
        if prop.key == 'position' and prop.where == 'transform':
            v = prop.actor.get('transform', {}).get('anchor', TRANSFORM_DEFAULTS['anchor'])
        else:
            v = prop.default()
    first = v['keys'][0]['v'] if isinstance(v, dict) and 'keys' in v else v
    return len(first) if isinstance(first, (list, tuple)) else 1


def apply(sc, by_id):
    """Replaces every targeted property by an FxTrack and checks the whole set. Raises SceneError."""
    items = parse_items(sc, by_id)
    if not items:
        return
    graph = {}
    # group by property
    groups = {}
    for it in items:
        groups.setdefault(it['prop'].base_path, []).append(it)
    for path, its in groups.items():
        if len(its) > MAX_PER_TARGET:
            raise SceneError(f'motionFx: at most {MAX_PER_TARGET} modifiers on {path}')
        for typ in TIME_STAGE:
            if sum(1 for it in its if it['type'] == typ) > 1:
                raise SceneError(f'motionFx: only one {typ} per property ({path})')
    # shapes and sources
    for it in items:
        n = _dims(it['prop'])
        tgt = 1 if it['comp'] is not None else n
        if it['comp'] is not None and it['comp'] >= n:
            raise SceneError(f'motionFx ({it["id"]}): {it["target"]} has no such component')
        if it['type'] == 'wiggle' and isinstance(it['amp'], list) and len(it['amp']) not in (1, tgt):
            raise SceneError(f'motionFx ({it["id"]}).amp: {tgt} numbers are needed for {it["target"]}')
        if it['type'] == 'wiggle' and isinstance(it['amp'], list) and len(it['amp']) == 1:
            it['amp'] = it['amp'][0]
        if it['type'] == 'link':
            sn = 1 if it['_srcComp'] is not None else _dims(it['_src'])
            if it['_srcComp'] is not None and it['_srcComp'] >= _dims(it['_src']):
                raise SceneError(f'motionFx ({it["id"]}): {it["source"]} has no such component')
            if sn not in (1, tgt):
                if tgt == 1:
                    raise SceneError(f'motionFx ({it["id"]}): {it["source"]} has {sn} numbers and {it["target"]} is one number; pick a component (.x .y .z)')
                raise SceneError(f'motionFx ({it["id"]}): {it["source"]} has {sn} numbers, {it["target"]} needs {tgt} (or one number, or pick a component .x .y .z)')
        if it['type'] == 'expr':
            for p in it.get('_refs', []):
                pn = 1 if p.comp is not None else _dims(p)
                if pn != 1:
                    raise SceneError(f'motionFx ({it["id"]}): prop({p.path!r}) is a vector; add .x, .y or .z')
    # dependency graph over the enabled items: target property -> the properties it reads
    deps = {}
    for it in items:
        if not it['enabled']:
            continue
        reads = []
        if it['type'] == 'link':
            reads.append(it['_src'].base_path)
        for p in it.get('_refs', []):
            reads.append(p.base_path)
        deps.setdefault(it['prop'].base_path, set()).update(reads)
    state = {}

    def visit(p, chain):
        if state.get(p) == 2:
            return
        if state.get(p) == 1:
            cyc = chain[chain.index(p):] + [p]
            raise SceneError('motionFx: dependency cycle ' + ' -> '.join(cyc))
        state[p] = 1
        for q in sorted(deps.get(p, ())):
            visit(q, chain + [p])
        state[p] = 2
    for p in sorted(deps):
        visit(p, [])
    # materialise the tracks (each affected actor gets its own transform dict first, so the raw scene is untouched)
    for it in items:
        if it['prop'].where == 'transform' and not it['prop'].actor.get('_fxOwn'):
            it['prop'].actor['transform'] = dict(it['prop'].actor.get('transform', {}))
            it['prop'].actor['_fxOwn'] = True
    by_path = {}
    for path, its in groups.items():
        prop = its[0]['prop']
        base = prop.stored()
        if base is None:
            if prop.key == 'position' and prop.where == 'transform':
                src = prop.container().get('anchor')
                base = _copy(src) if src is not None else list(TRANSFORM_DEFAULTS['anchor'])
            else:
                base = prop.default()
        tr = FxTrack(prop, base)
        tr.items = its
        for it in its:
            if it['type'] == 'loop':
                if not tr.keyed or len(base['keys']) < 2:
                    raise SceneError(f'motionFx ({it["id"]}): a loop needs at least two keys on {it["target"]}')
        prop.container()[prop.key] = tr
        by_path[path] = prop
    for tr in [p.stored() for p in by_path.values()]:
        tr.graph = _Graph(by_id)
    check_values(sc, by_id, [p.stored() for p in by_path.values()])


def _copy(v):
    if isinstance(v, dict) and 'keys' in v:
        return {'keys': [{**k, 'v': list(k['v']) if isinstance(k['v'], list) else k['v']} for k in v['keys']]}
    return list(v) if isinstance(v, list) else v


class _Graph:
    """prop("path") lookups of an expression (component allowed)."""

    def __init__(self, by_id):
        self.by_id = by_id
        self.cache = {}

    def __getitem__(self, path):
        if path not in self.cache:
            self.cache[path] = resolve_path(self.by_id, path, f'prop({path!r})')
        return self.cache[path]


def check_values(sc, by_id, tracks):
    """The constraints stage: every modified property is finite at every frame and every key time of the
    scene, and the camera still builds. Raises SceneError naming the modifier."""
    fps, dur = sc.design_fps, sc.design_duration
    times = {i / fps for i in range(int(math.floor(dur * fps + 1e-9)) + 1)}
    for tr in tracks:
        times.update(float(k['t']) for k in tr['keys'])
    times = sorted(times)
    cams = {tr.prop.actor['id']: tr.prop.actor for tr in tracks if tr.prop.actor['type'] == 'camera'}
    for tr in tracks:
        for t in times:
            try:
                tr.eval(t, True)
            except (_NonFinite, ZeroDivisionError, OverflowError, ValueError) as e:
                what = getattr(e, 'what', None) or 'a non-finite number'
                raise SceneError(f'{tr.prop.base_path}: the motion gives {what} at t={t:.4g} s (finite numbers only)') from None
    for cam in cams.values():
        for t in times:
            sm._camera_basis(cam, t, None)  # zoom, focal length > 0, position != anchor


# ----------------------------------------------------------------------------------------------
# Reading back (for describe and the golden contract)

def targets(sc):
    """[(path, FxTrack)] of every modified property, in a stable order."""
    out = []
    for a in sc.actors:
        if a.get('_parent') is not None:
            continue
        for where, key in [('actor', k) for k in (sm.CAMERA_DEFAULTS if a['type'] == 'camera' else ('depthPx',))] + \
                          ([('transform', k) for k in TRANSFORM_KEYS] if a['type'] != 'camera' else []):
            c = a.get('transform', {}) if where == 'transform' else a
            v = c.get(key)
            if isinstance(v, FxTrack):
                out.append((f'{a["id"]}.{"transform." if where == "transform" else ""}{key}', v))
    return out


def contract(sc, times):
    """{path: [value at each time]}: what the native mirror must evaluate to (tier A)."""
    return {p: [[float(x) for x in (v if isinstance(v, list) else [v])] for v in (tr.fx_at(t) for t in times)]
            for p, tr in targets(sc)}
