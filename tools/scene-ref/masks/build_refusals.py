#!/usr/bin/env python3
"""Writes golden/refusals.json: scenes the reference refuses, with its exact sentence.

  python3 -I tools/scene-ref/masks/build_refusals.py

The native loader test (tests/tst_scenemask.cpp) loads each doc and must refuse it with the same sentence.
"""
import copy
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import scene_core as core  # noqa: E402
from scene_core import SceneError  # noqa: E402


def plate(r):
    return next(a for a in r['actors'] if a['id'] == 'plate')


def actor(r, i):
    return next(a for a in r['actors'] if a['id'] == i)


def cycle(r):
    actor(r, 'bar')['matte'] = {'source': 'plate'}
    plate(r)['matte'] = {'source': 'bar'}


CASES = (
    ('v2 keys in a version 1 scene', lambda r: r.update(version=1)),
    ('first mask must be add', lambda r: plate(r)['masks'][0].update(mode='subtract')),
    ('unknown shape', lambda r: plate(r)['masks'][0].update(shape='star')),
    ('unknown mask key', lambda r: plate(r)['masks'][0].update(wobble=1)),
    ('ellipse without centre', lambda r: plate(r)['masks'][0].pop('center')),
    ('box on an ellipse', lambda r: plate(r)['masks'][0].update(box=[0, 0, 1, 1])),
    ('zero radius', lambda r: plate(r)['masks'][0].update(radii=[0, 10])),
    ('negative feather', lambda r: plate(r)['masks'][0].update(feather=-1)),
    ('opacity above 1', lambda r: plate(r)['masks'][0].update(opacity=1.5)),
    ('invert is not a bool', lambda r: plate(r)['masks'][0].update(invert='yes')),
    ('duplicate mask id', lambda r: plate(r)['masks'].append(dict(plate(r)['masks'][0]))),
    ('masks is not a list', lambda r: plate(r).update(masks={})),
    ('path with two points', lambda r: plate(r)['masks'].__setitem__(
        0, {'id': 'p', 'shape': 'path', 'points': [[0, 0], [1, 1]]})),
    ('path point counts differ between keys', lambda r: plate(r)['masks'].__setitem__(
        0, {'id': 'p', 'shape': 'path', 'points': {'keys': [
            {'t': 0, 'v': [[0, 0], [9, 0], [9, 9]]}, {'t': 1, 'v': [[0, 0], [9, 0], [9, 9], [0, 9]]}]}})),
    ('matte source missing', lambda r: plate(r).update(matte={'source': 'ghost'})),
    ('matte of itself', lambda r: plate(r).update(matte={'source': 'plate'})),
    ('unknown matte mode', lambda r: plate(r).update(matte={'source': 'bar', 'mode': 'gamma'})),
    ('unknown matte key', lambda r: plate(r).update(matte={'source': 'bar', 'extra': 1})),
    ('camera as matte', lambda r: plate(r).update(matte={'source': 'camera'})),
    ('matte cycle', cycle),
    ('masks on a camera', lambda r: actor(r, 'camera').update(masks=[])),
)


def main():
    raw = json.loads((HERE / 'scenes' / '01_iris_feather.scene.json').read_text(encoding='utf-8'))
    out = []
    for name, mutate in CASES:
        r = copy.deepcopy(raw)
        mutate(r)
        try:
            core.load_scene(r)
        except SceneError as e:
            out.append({'name': name, 'doc': r, 'error': str(e)})
        else:
            raise SystemExit(f'the reference accepted "{name}"')
    (HERE / 'golden' / 'refusals.json').write_text(json.dumps(out, separators=(',', ':')) + '\n')
    print(len(out), 'refusals')


if __name__ == '__main__':
    main()
