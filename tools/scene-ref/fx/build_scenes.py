"""Writes the six golden scenes of the motion expressions (fx/scenes/*.scene.json).

Run from tools/scene-ref:  python3 -I fx/build_scenes.py
They reuse the plate / title / subtitle / bar of the motion goldens (2 s, 25 fps, sprite2x).
"""
import copy
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
BASE = json.loads((HERE.parent / 'motion' / 'scenes' / '06_parent_chain.scene.json').read_text())


def keys(*ks):
    return {'keys': [dict(t=t, v=v, **({'ease': e} if e else {})) for t, v, e in ks]}


def actors(**tr):
    """plate, title, subtitle, bar with their transforms (tr: id -> dict) and optional extras."""
    plate = {'id': 'plate', 'role': 'carrier', 'type': 'rect', 'box': [400, 330, 1519, 749], 'color': 'PLATE'}
    title = {'id': 'title', 'role': 'title', 'type': 'text', 'text': 'Motion Expressions', 'font': 'semi', 'size': 96,
             'color': 'WHITE', 'at': {'baseline': [480, 560]}}
    sub = {'id': 'subtitle', 'role': 'subtitle', 'type': 'text', 'text': 'Dafin fx golden', 'font': 'regular', 'size': 36,
           'color': 'SOFT', 'at': {'baseline': [484, 628]}}
    bar = {'id': 'bar', 'role': 'accent', 'type': 'rect', 'box': [480, 664, 899, 671], 'color': 'AQUA'}
    out = []
    for a in (plate, title, sub, bar):
        extra = tr.get(a['id'], {})
        a.update(copy.deepcopy(extra))
        out.append(a)
    return out


def scene(name, label, acts, fx, blur=None, pre=()):
    d = copy.deepcopy(BASE)
    d['id'] = f'dafin.fx-golden.{name}'
    d['label'] = label
    d['category'] = 'Motion expression goldens (tests only)'
    d['actors'] = list(copy.deepcopy(list(pre))) + acts
    d['motionFx'] = fx
    if blur:
        d['motionBlur'] = blur
    d.pop('motionBlur', None) if not blur else None
    (HERE / 'scenes' / f'{name}.scene.json').write_text(json.dumps(d, indent=1) + '\n')


CAM = {'id': 'camera', 'type': 'camera', 'active': True}
T_ANCHOR = {'anchor': [480, 560], 'position': [480, 560]}
S_ANCHOR = {'anchor': [484, 628], 'position': [484, 628]}
B_ANCHOR = {'anchor': [480, 664]}

# 01 wiggle: handheld camera from modifiers, a 2-D position wiggle, one component, an opacity wiggle
cam1 = dict(CAM, zoom=keys((0, 1.0, 'smoothstep'), (2, 1.1, None)))
scene('01_wiggle', 'Wiggle: camera, position, one component, opacity',
      actors(title={'transform': dict(T_ANCHOR)}, subtitle={'transform': dict(S_ANCHOR)},
             bar={'transform': {'opacity': 0.85}}),
      [{'id': 'cam-pos', 'type': 'wiggle', 'target': 'camera.position', 'freqHz': 6, 'amp': [3, 2, 0], 'seed': 11},
       {'id': 'cam-roll', 'type': 'wiggle', 'target': 'camera.rotationDeg', 'freqHz': 6, 'amp': [0, 0, 0.2], 'seed': 11},
       {'id': 'title-w', 'type': 'wiggle', 'target': 'title.transform.position', 'freqHz': 3, 'amp': [8, 5], 'seed': 7},
       {'id': 'sub-y', 'type': 'wiggle', 'target': 'subtitle.transform.position.y', 'freqHz': 2.5, 'amp': 6, 'seed': 5},
       {'id': 'bar-op', 'type': 'wiggle', 'target': 'bar.transform.opacity', 'freqHz': 8, 'amp': 0.15, 'seed': 2}],
      pre=[cam1])

# 02 loop: pingpong on a null, cycle on a vector, offset on a scalar
scene('02_loop', 'Loop: pingpong, cycle, offset',
      actors(plate={'parent': 'rig'}, title={'parent': 'rig', 'transform': {
          'anchor': [480, 560], 'position': keys((0, [480, 560], 'easeOutCubic'), (0.8, [560, 560], None))}},
             bar={'transform': dict(B_ANCHOR, scale=keys((0.25, 1.0, 'smoothstep'), (1.0, 1.3, None)))}),
      [{'id': 'rig-pp', 'type': 'loop', 'target': 'rig.transform.rotationDeg', 'mode': 'pingpong'},
       {'id': 'title-cy', 'type': 'loop', 'target': 'title.transform.position', 'mode': 'cycle'},
       {'id': 'bar-off', 'type': 'loop', 'target': 'bar.transform.scale', 'mode': 'offset'}],
      pre=[CAM, {'id': 'rig', 'type': 'null', 'transform': {'anchor': [960, 540], 'rotationDeg': keys((0, 0, 'smoothstep'), (1, 20, None))}}])

# 03 link: a link to a keyed null, a link to a modified property (chain), a component source, an opacity link
scene('03_link', 'Link: scale and offset, chain, component source',
      actors(plate={'transform': {'depthPx': 0}}, title={'parent': 'rig', 'transform': dict(T_ANCHOR, opacity=keys((0, 1.0, 'linear'), (2, 0.4, None)))},
             subtitle={'transform': dict(S_ANCHOR)}, bar={'transform': {'opacity': 1.0}}),
      [{'id': 'title-rot', 'type': 'link', 'target': 'title.transform.rotationDeg', 'source': 'rig.transform.rotationDeg', 'scale': -0.5, 'offset': 2},
       {'id': 'title-w', 'type': 'wiggle', 'target': 'title.transform.position', 'freqHz': 3, 'amp': [8, 5], 'seed': 7},
       {'id': 'sub-follow', 'type': 'link', 'target': 'subtitle.transform.position', 'source': 'title.transform.position', 'scale': 0.5, 'mode': 'add'},
       {'id': 'bar-fade', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'title.transform.opacity'},
       {'id': 'plate-depth', 'type': 'link', 'target': 'plate.depthPx', 'source': 'title.transform.position.x', 'scale': 0.5, 'offset': -200}],
      pre=[CAM, {'id': 'rig', 'type': 'null', 'transform': {'anchor': [960, 540], 'rotationDeg': keys((0, 0, 'smoothstep'), (2, 20, None))}}])

# 04 ease and time offset: overshoot, bounce, a delayed copy of the same keys
tpos = keys((0, [480, 560], 'overshoot'), (0.8, [600, 560], 'bounce'), (1.6, [520, 560], None))
scene('04_ease_offset', 'Overshoot and bounce keys, a delayed copy',
      actors(title={'transform': dict(anchor=[480, 560], position=copy.deepcopy(tpos))},
             subtitle={'transform': dict(anchor=[484, 628], position=keys((0, [484, 628], 'overshoot'), (0.8, [604, 628], 'bounce'), (1.6, [524, 628], None)))},
             bar={'transform': dict(B_ANCHOR, scale=keys((0.2, 1.0, 'bounce'), (1.0, 1.5, None)))}),
      [{'id': 'sub-late', 'type': 'timeOffset', 'target': 'subtitle.transform.position', 'seconds': -0.2},
       {'id': 'bar-early', 'type': 'timeOffset', 'target': 'bar.transform.scale', 'seconds': 0.1}],
      pre=[CAM])

# 05 expressions: string form, JSON AST form, prop(), index, every whitelisted function
ast = {'fn': 'lerp', 'args': [0.3, 1.0, {'op': '+', 'args': [{'op': '*', 'args': [{'fn': 'noise', 'args': [{'var': 'time'}, 4, 9, 0]}, 0.5]}, 0.5]}]}
scene('05_expr', 'Expressions: string and JSON AST',
      actors(plate={'transform': {'anchor': [960, 540], 'scale': 1.0}},
             title={'transform': dict(T_ANCHOR, rotationDeg=keys((0, 0, 'smoothstep'), (2, 10, None)))},
             subtitle={'transform': dict(S_ANCHOR, opacity=1.0)}, bar={'transform': {'opacity': 1.0}}),
      [{'id': 'title-sway', 'type': 'expr', 'target': 'title.transform.rotationDeg', 'expr': 'value + 6 * sin(time * 4)'},
       {'id': 'sub-in', 'type': 'expr', 'target': 'subtitle.transform.opacity', 'expr': 'clamp(mapRange(time, 0.2, 1.2, 0, 1), 0, 1)'},
       {'id': 'bar-ast', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': ast},
       {'id': 'plate-follow', 'type': 'expr', 'target': 'plate.transform.scale', 'expr': 'min(1.1, max(1, 1 + 0.05 * prop("title.transform.rotationDeg")))'},
       {'id': 'sub-index', 'type': 'expr', 'target': 'subtitle.transform.position', 'expr': 'value + (index + 1) * 3 * cos(time * 2) - noise(time, 3, 4, index) / 2'}],
      pre=[CAM])

# 06 everything together, with motion blur: sub-frame samples must also agree
scene('06_chain', 'All of it: camera, parents, blur',
      actors(plate={'parent': 'rig', 'transform': {'depthPx': 300}}, title={'parent': 'rig', 'parentTimeOffsetFrames': -3,
             'transform': dict(T_ANCHOR, rotationDeg=keys((0, -4, 'smoothstep'), (1, 4, None)))},
             subtitle={'parent': 'title', 'transform': dict(S_ANCHOR)}, bar={'transform': dict(B_ANCHOR, scale=keys((0.25, 1.0, 'smoothstep'), (1.0, 1.3, None)))}),
      [{'id': 'rig-w', 'type': 'wiggle', 'target': 'rig.transform.rotationDeg', 'freqHz': 4, 'amp': 3, 'seed': 21},
       {'id': 'title-pp', 'type': 'loop', 'target': 'title.transform.rotationDeg', 'mode': 'pingpong'},
       {'id': 'sub-link', 'type': 'link', 'target': 'subtitle.transform.rotationDeg', 'source': 'title.transform.rotationDeg', 'scale': -0.5},
       {'id': 'bar-cy', 'type': 'loop', 'target': 'bar.transform.scale', 'mode': 'cycle'},
       {'id': 'cam-pos', 'type': 'wiggle', 'target': 'camera.position', 'freqHz': 7, 'amp': [2, 1.5, 0], 'seed': 1},
       {'id': 'bar-ex', 'type': 'expr', 'target': 'bar.transform.rotationDeg', 'expr': '2 * sin(time * 6)'}],
      blur={'enabled': True, 'shutterAngleDeg': 180, 'shutterPhaseDeg': 0, 'samples': 4},
      pre=[dict(CAM, position={'keys': [{'t': 0, 'v': [960, 540, -1920], 'ease': 'smoothstep'}, {'t': 2, 'v': [960, 540, -1745.45]}]}),
           {'id': 'rig', 'type': 'null', 'transform': {'anchor': [960, 540], 'rotationDeg': 0}}])
print('6 scenes written')
