#!/usr/bin/env python3
"""Writes the shape/operator test scenes (tools/scene-ref/shapes/scenes/*.scene.json).

  python3 -I tools/scene-ref/shapes/build_scenes.py

The four presets of the editor (Radial Burst, Grid, Trail, Ripple) are scenes 02-05; the editor's
presets (src/qml/.../ShapeOperatorPresets.js) write exactly the operator blocks used here.
"""
import json
import math
from pathlib import Path

OUT = Path(__file__).resolve().parent / 'scenes'
K = 0.5522847498307936  # cubic circle constant


def circle(cx, cy, r):
    return [{'p': [cx, cy - r], 'in': [-K * r, 0], 'out': [K * r, 0]},
            {'p': [cx + r, cy], 'in': [0, -K * r], 'out': [0, K * r]},
            {'p': [cx, cy + r], 'in': [K * r, 0], 'out': [-K * r, 0]},
            {'p': [cx - r, cy], 'in': [0, K * r], 'out': [0, -K * r]}]


def star(cx, cy, ro, ri, n=5):
    pts = []
    for i in range(2 * n):
        r = ro if i % 2 == 0 else ri
        a = -math.pi / 2 + i * math.pi / n
        pts.append([round(cx + r * math.cos(a), 6), round(cy + r * math.sin(a), 6)])
    return pts


def scene(sid, label, actors, duration=2.0):
    return {'format': 'dafin.scene-title', 'version': 2, 'id': 'dafin.shapes-golden.' + sid, 'label': label,
            'category': 'Shape goldens (tests only)', 'canvas': {'width': 1920, 'height': 1080},
            'timing': {'duration': duration, 'fps': 25, 'cadence': 'match'},
            'render': {'profile': 'sprite2x', 'mixColor': 'DARK'},
            'preview': {'background': {'kind': 'base'}, 'encode': {'preset': 'veryfast', 'crf': 18}},
            'palette': {'DARK': [9, 12, 17], 'WHITE': [242, 243, 240], 'AQUA': [123, 209, 192], 'GOLD': [236, 190, 96],
                        'CORAL': [240, 120, 104], 'SOFT': [165, 177, 187]},
            'actors': actors}


def stroke(color, width, cap='round', join='round', **kw):
    return {'color': color, 'width': width, 'cap': cap, 'join': join, **kw}


S = {}
S['01_pen_drawon'] = scene('pen_drawon', 'Pen: draw-on, caps, dashes', [
    {'id': 'curve', 'type': 'path',
     'nodes': [{'p': [300, 760], 'out': [140, -260]}, {'p': [760, 360], 'in': [-160, 160], 'out': [160, -160]},
               {'p': [1180, 700], 'in': [-150, -170], 'out': [150, 170]}, {'p': [1620, 320], 'in': [-170, 150]}],
     'stroke': stroke('AQUA', 22), 'in': {'start': 0.2, 'dur': 1.2, 'ease': 'smoothstep', 'from': {'progress': 0, 'opacity': 1}}},
    {'id': 'dots', 'type': 'path', 'closed': True, 'nodes': circle(960, 540, 300),
     'stroke': stroke('GOLD', 10, dash=[1, 26], dashOffset={'keys': [{'t': 0, 'v': 0}, {'t': 2, 'v': 78}]}),
     'trim': {'start': 0.0, 'end': 0.75, 'offset': {'keys': [{'t': 0, 'v': 0.0}, {'t': 2, 'v': 0.25}]}}},
    {'id': 'butt', 'type': 'path', 'points': [[300, 900], [900, 900], [900, 960]], 'stroke': stroke('CORAL', 30, 'butt', 'miter')},
    {'id': 'square', 'type': 'path', 'points': [[1020, 900], [1620, 900], [1620, 960]], 'stroke': stroke('WHITE', 30, 'square', 'bevel')},
])
S['02_radial_burst'] = scene('radial_burst', 'Radial Burst', [
    {'id': 'burst', 'type': 'path', 'points': [[960, 300], [960, 180]], 'stroke': stroke('GOLD', 16),
     'operators': [{'type': 'repeater', 'count': 12, 'anchor': [960, 540], 'rotationStepDeg': 30, 'opacityStep': -0.04}],
     'in': {'start': 0.1, 'dur': 0.8, 'ease': 'easeOutCubic', 'from': {'progress': 0, 'opacity': 1}}},
])
S['03_grid'] = scene('grid', 'Grid', [
    {'id': 'cell', 'type': 'path', 'closed': True, 'nodes': circle(560, 300, 54), 'fill': 'AQUA',
     'stroke': stroke('WHITE', 6),
     'operators': [{'type': 'repeater', 'count': 6, 'positionStep': [160, 0], 'opacityStep': -0.05},
                   {'type': 'repeater', 'count': 4, 'positionStep': [0, 160], 'scaleStep': -0.06}]},
])
S['04_trail'] = scene('trail', 'Trail', [
    {'id': 'head', 'type': 'path', 'closed': True, 'nodes': circle(1500, 540, 70), 'fill': 'CORAL',
     'operators': [{'type': 'repeater', 'count': 10, 'positionStep': [-110, 40], 'scaleStep': -0.08, 'opacityStep': -0.09}]},
])
S['05_ripple'] = scene('ripple', 'Ripple', [
    {'id': 'ring', 'type': 'path', 'closed': True, 'nodes': circle(960, 540, 90), 'stroke': stroke('AQUA', 8),
     'operators': [{'type': 'repeater', 'count': 5, 'anchor': [960, 540],
                    'scaleStep': {'keys': [{'t': 0, 'v': 0.0}, {'t': 2, 'v': 0.7, 'ease': 'easeOutCubic'}]}, 'opacityStep': -0.2}]},
])
S['06_offset_merge'] = scene('offset_merge', 'Offset Path and Merge Paths', [
    {'id': 'star', 'type': 'path', 'closed': True, 'points': star(560, 540, 260, 110), 'fill': [123, 209, 192, 90],
     'stroke': stroke('AQUA', 6, 'butt', 'miter'),
     'operators': [{'type': 'offsetPath', 'amount': {'keys': [{'t': 0, 'v': 0}, {'t': 2, 'v': 36}]}, 'join': 'miter', 'miterLimit': 4}]},
    {'id': 'star_round', 'type': 'path', 'closed': True, 'points': star(560, 540, 260, 110), 'stroke': stroke('GOLD', 4),
     'operators': [{'type': 'offsetPath', 'amount': 36, 'join': 'round'}]},
    {'id': 'donut', 'type': 'path',
     'contours': [{'closed': True, 'nodes': circle(1360, 540, 250)},
                  {'closed': True, 'nodes': circle(1360, 540, 130), 'mode': 'subtract'},
                  {'closed': True, 'nodes': circle(1500, 420, 150), 'mode': 'exclude'}],
     'fill': 'CORAL', 'stroke': stroke('WHITE', 5), 'operators': [{'type': 'mergePaths'}]},
])
for k, v in S.items():
    (OUT / f'{k}.scene.json').write_text(json.dumps(v, indent=1) + '\n')
print('wrote', len(S), 'scenes')
