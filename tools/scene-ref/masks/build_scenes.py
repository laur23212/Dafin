#!/usr/bin/env python3
"""Writes the mask / matte golden scenes (masks/scenes/*.scene.json) from the motion goldens' header.

  python3 -I tools/scene-ref/masks/build_scenes.py

Test data, not shipped scenes. 2 s, 25 fps, 1920x1080, sprite2x. Review the diff after a change,
then regenerate the goldens: `compare.py masks write`.
"""
import copy
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
BASE = json.loads((HERE.parent / 'motion' / 'scenes' / '01_zoom_in.scene.json').read_text(encoding='utf-8'))
CAMERA = {'id': 'camera', 'type': 'camera', 'active': True}


def scene(name, label, actors, blur=None):
    s = copy.deepcopy(BASE)
    s['id'] = f'dafin.mask-golden.{name}'
    s['label'] = label
    s['category'] = 'Mask goldens (tests only)'
    s['actors'] = actors
    if blur:
        s['motionBlur'] = blur
    return s


def rect(i, box, color, **kw):
    return {'id': i, 'type': 'rect', 'box': box, 'color': color, **kw}


def title(**kw):
    return {'id': 'title', 'role': 'title', 'type': 'text', 'text': 'Masks and mattes', 'font': 'semi', 'size': 96,
            'color': 'WHITE', 'at': {'baseline': [480, 560]}, **kw}


def keys(*kv, ease='smoothstep'):
    return {'keys': [{'t': t, 'v': v, **({'ease': ease} if i < len(kv) - 1 else {})} for i, (t, v) in enumerate(kv)]}


S = {}

# 1. An iris: an ellipse that opens with a feathered edge; a bar that grows out of a shrinking expansion.
S['01_iris_feather'] = scene('iris_feather', 'Animated ellipse, feather and expansion', [
    CAMERA,
    rect('plate', [400, 330, 1519, 749], 'PLATE', masks=[
        {'id': 'iris', 'shape': 'ellipse', 'center': [960, 540], 'radii': keys((0, [10, 10]), (1.6, [420, 260])),
         'feather': keys((0, 0), (1.6, 30))}]),
    title(),
    rect('bar', [480, 664, 899, 671], 'AQUA', masks=[
        {'id': 'grow', 'shape': 'rect', 'box': [470, 650, 910, 690], 'expansion': keys((0, -30), (1.2, 0)), 'feather': 6}]),
])

# 2. add / subtract / intersect, a disabled mask, an inverted one, a keyframed freehand path.
S['02_combine_modes'] = scene('combine_modes', 'Add, subtract, intersect, invert, disabled, keyed path', [
    CAMERA,
    rect('plate', [400, 330, 1519, 749], 'PLATE', masks=[
        {'id': 'a', 'shape': 'rect', 'box': [420, 350, 1500, 730]},
        {'id': 'b', 'shape': 'ellipse', 'center': [960, 540], 'radii': [260, 140], 'mode': 'subtract', 'feather': 20},
        {'id': 'c', 'shape': 'path', 'mode': 'intersect',
         'points': keys((0, [[400, 330], [1500, 360], [1519, 740], [1100, 749], [700, 700], [420, 600]]),
                        (1.6, [[560, 330], [1519, 330], [1480, 749], [900, 749], [600, 640], [400, 520]]))},
        {'id': 'd', 'shape': 'ellipse', 'center': [700, 400], 'radii': [200, 200], 'enabled': False}]),
    title(masks=[
        {'id': 'cut', 'shape': 'path', 'invert': True, 'feather': 4,
         'points': [[560, 470], [900, 470], [820, 570], [600, 570]]},
        {'id': 'rim', 'shape': 'ellipse', 'center': [700, 520], 'radii': [60, 40], 'mode': 'add', 'opacity': 0.5}]),
    rect('bar', [480, 664, 899, 671], 'AQUA', masks=[
        {'id': 'tilt', 'shape': 'rect', 'box': [480, 650, 900, 690], 'rotationDeg': keys((0, 0), (1.6, 12)), 'expansion': 3}]),
])

# 3. The four matte modes. Every pair is a source (hidden) and a target of the same box.
def pair(n, x0, y0, mode, invert, src):
    box = [x0, y0, x0 + 400, y0 + 200]
    return [src(f'src{n}', box),
            rect(f'tgt{n}', box, 'AQUA', matte={'source': f'src{n}', 'mode': mode, 'invert': invert})]


def soft_ellipse(i, box):  # alpha edge: a SOFT plate under a feathered ellipse mask
    return rect(i, box, 'SOFT', masks=[{'id': 'e', 'shape': 'ellipse', 'center': [(box[0] + box[2]) / 2, (box[1] + box[3]) / 2],
                                        'radii': [170, 80], 'feather': 24}])


def halves(i, box):  # luma edge: white left half, dark right half, a feathered ellipse over both
    mid = (box[0] + box[2]) // 2
    return {'id': i, 'type': 'group', 'children': [
        {'id': f'{i}_l', 'type': 'rect', 'box': [box[0], box[1], mid, box[3]], 'color': 'WHITE'},
        {'id': f'{i}_r', 'type': 'rect', 'box': [mid, box[1], box[2], box[3]], 'color': 'SOFT'}]}


S['03_matte_modes'] = scene('matte_modes', 'Alpha, inverted alpha, luma and inverted luma mattes', [
    CAMERA,
    rect('back', [300, 200, 1620, 880], 'DARK'),
    *pair(1, 360, 240, 'alpha', False, soft_ellipse),
    *pair(2, 1160, 240, 'alpha', True, soft_ellipse),
    *pair(3, 360, 560, 'luma', False, halves),
    *pair(4, 1160, 560, 'luma', True, halves),
])

# 4. A group is the matte; the target moves under a dolly camera with motion blur (the warped path).
S['04_matte_camera_blur'] = scene('matte_camera_blur', 'Group matte and masks under a dolly camera with blur', [
    {**CAMERA, 'position': keys((0, [960, 540, -1920]), (2, [960, 540, -1745.45]))},
    rect('plate', [400, 330, 1519, 749], 'PLATE', depthPx=300, masks=[
        {'id': 'r', 'shape': 'rect', 'box': [440, 360, 1480, 720], 'feather': 16, 'expansion': -10}],
         matte={'source': 'type', 'mode': 'alpha', 'invert': False}),
    {'id': 'type', 'type': 'group', 'depthPx': 300,
     'transform': {'anchor': [960, 540], 'position': keys((0, [760, 540]), (2, [1160, 540]))},
     'children': [
         {'id': 'type_t', 'type': 'text', 'text': 'MATTE', 'font': 'semi', 'size': 320, 'color': 'WHITE',
          'at': {'baseline': [520, 640]}}]},
    title(motionBlur=False),
], blur={'enabled': True, 'shutterAngleDeg': 180, 'shutterPhaseDeg': 0, 'samples': 8})

# 5. A mask under perspective: the feather is in output pixels, the outline is projected.
S['05_mask_perspective'] = scene('mask_perspective', 'Masks on a plane in perspective (yaw)', [
    {**CAMERA, 'position': [1260, 540, -1500],
     'rotationDeg': keys((0, [0, 0, 0]), (2, [0, 14, 0]))},
    rect('plate', [400, 330, 1519, 749], 'PLATE', depthPx=200, masks=[
        {'id': 'ring', 'shape': 'ellipse', 'center': [960, 540], 'radii': [480, 190], 'feather': 40, 'expansion': 12},
        {'id': 'hole', 'shape': 'ellipse', 'center': [960, 540], 'radii': [200, 70], 'mode': 'subtract', 'feather': 10}]),
    title(masks=[{'id': 'sweep', 'shape': 'rect', 'box': keys((0, [470, 440, 480, 620]), (1.6, [470, 440, 1010, 620])), 'feather': 20}]),
])

MANIFEST = {'01_iris_feather': [0, 12, 25, 49], '02_combine_modes': [0, 13, 25, 49], '03_matte_modes': [0, 25],
            '04_matte_camera_blur': [0, 13, 25, 49], '05_mask_perspective': [0, 13, 25, 49]}

if __name__ == '__main__':
    for n, s in S.items():
        (HERE / 'scenes' / f'{n}.scene.json').write_text(json.dumps(s, indent=1) + '\n', encoding='utf-8')
        print('wrote', n)
    (HERE / 'golden').mkdir(exist_ok=True)
    (HERE / 'golden' / 'manifest.json').write_text(json.dumps(MANIFEST, indent=1) + '\n')
