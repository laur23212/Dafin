"""Writes fx/golden/refusals.json: documents the loader must refuse and the reference's exact sentence.

Run from tools/scene-ref:  python3 -I fx/build_refusals.py
The native test (tst_scenefx) loads every document and compares the sentence.
"""
import copy
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import scene_core as core  # noqa: E402

BASE = json.loads((HERE / 'scenes' / '01_wiggle.scene.json').read_text())
FX = BASE['motionFx']
W = {'id': 'w', 'type': 'wiggle', 'target': 'title.transform.position', 'freqHz': 2, 'amp': [4, 4], 'seed': 1}


def doc(fx=None, mutate=None, version=2):
    d = copy.deepcopy(BASE)
    d['version'] = version
    d['motionFx'] = fx if fx is not None else []
    if mutate:
        mutate(d)
    return d


def with_(item, **kw):
    x = copy.deepcopy(item)
    for k, v in kw.items():
        if v is None:
            x.pop(k, None)
        else:
            x[k] = v
    return x


def two_keys(d):
    d['actors'][2]['transform']['rotationDeg'] = {'keys': [{'t': 0, 'v': 0}, {'t': 1, 'v': 10}]}  # subtitle? set below


CASES = [
    ('v1 file with motionFx', doc([W], version=1)),
    ('motionFx is not a list', doc({'a': 1})),
    ('item is not an object', doc([3])),
    ('unknown type', doc([with_(W, type='shake')])),
    ('unknown key', doc([with_(W, speed=3)])),
    ('missing id', doc([with_(W, id=None)])),
    ('bad id characters', doc([with_(W, id='a b')])),
    ('duplicate id', doc([W, with_(W, target='bar.transform.opacity', amp=0.1)])),
    ('enabled is not a bool', doc([with_(W, enabled='yes')])),
    ('target without an actor', doc([with_(W, target='nobody.transform.position')])),
    ('target without a property', doc([with_(W, target='title.transform.skew')])),
    ('camera has no transform', doc([with_(W, target='camera.transform.position')])),
    ('target property written bare', doc([with_(W, target='title.position')])),
    ('target is not a string', doc([with_(W, target=5)])),
    ('wiggle without amp', doc([with_(W, amp=None)])),
    ('wiggle frequency zero', doc([with_(W, freqHz=0)])),
    ('wiggle frequency too high', doc([with_(W, freqHz=500)])),
    ('wiggle seed negative', doc([with_(W, seed=-1)])),
    ('wiggle amp is text', doc([with_(W, amp='big')])),
    ('wiggle amp list too long', doc([with_(W, amp=[1, 2, 3, 4])])),
    ('wiggle amp list wrong size', doc([with_(W, amp=[1, 2, 3])])),
    ('wiggle amp too large', doc([with_(W, amp=[1e9, 1])])),
    ('component out of range', doc([with_(W, target='title.transform.position.z', amp=2)])),
    ('loop with a bad mode', doc([{'id': 'l', 'type': 'loop', 'target': 'title.transform.position', 'mode': 'forever'}])),
    ('loop on a component', doc([{'id': 'l', 'type': 'loop', 'target': 'title.transform.position.x'}])),
    ('loop on a constant', doc([{'id': 'l', 'type': 'loop', 'target': 'title.transform.position'}])),
    ('timeOffset without seconds', doc([{'id': 't', 'type': 'timeOffset', 'target': 'title.transform.position'}])),
    ('timeOffset too long', doc([{'id': 't', 'type': 'timeOffset', 'target': 'title.transform.position', 'seconds': 5000}])),
    ('timeOffset on a component', doc([{'id': 't', 'type': 'timeOffset', 'target': 'title.transform.position.x', 'seconds': 1}])),
    ('two timeOffsets', doc([{'id': 't1', 'type': 'timeOffset', 'target': 'title.transform.position', 'seconds': 1},
                             {'id': 't2', 'type': 'timeOffset', 'target': 'title.transform.position', 'seconds': 2}])),
    ('link without source', doc([{'id': 'k', 'type': 'link', 'target': 'bar.transform.opacity'}])),
    ('link source missing', doc([{'id': 'k', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'ghost.depthPx'}])),
    ('link mode', doc([{'id': 'k', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'title.transform.opacity', 'mode': 'mix'}])),
    ('link scale is text', doc([{'id': 'k', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'title.transform.opacity', 'scale': 'x'}])),
    ('link vector into scalar', doc([{'id': 'k', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'title.transform.position'}])),
    ('link of 3 numbers into 2', doc([{'id': 'k', 'type': 'link', 'target': 'title.transform.position', 'source': 'camera.position'}])),
    ('link source component out of range', doc([{'id': 'k', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'title.transform.position.z'}])),
    ('link to itself', doc([{'id': 'k', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'bar.transform.opacity'}])),
    ('link cycle of two', doc([{'id': 'a', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'title.transform.opacity'},
                               {'id': 'b', 'type': 'link', 'target': 'title.transform.opacity', 'source': 'bar.transform.opacity'}])),
    ('cycle through an expression', doc([{'id': 'a', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'prop("title.transform.opacity") * 2'},
                                         {'id': 'b', 'type': 'link', 'target': 'title.transform.opacity', 'source': 'bar.transform.opacity'}])),
    ('expr without expr', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity'}])),
    ('expr is empty', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': ''}])),
    ('expr unknown name', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'value * speed'}])),
    ('expr function not allowed', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'abs(value)'}])),
    ('expr wrong argument count', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'clamp(value, 0)'}])),
    ('expr sin with text', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'sin("a")'}])),
    ('expr unclosed parenthesis', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': '(value + 1'}])),
    ('expr ends too early', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'value +'}])),
    ('expr unexpected character', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'value % 2'}])),
    ('expr unexpected number', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'value 2'}])),
    ('expr power is not allowed', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'value ** 2'}])),
    ('expr prop without quotes', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'prop(title)'}])),
    ('expr prop of a vector', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'prop("title.transform.position")'}])),
    ('expr prop missing', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'prop("ghost.depthPx")'}])),
    ('expr too long', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': '1+' * 250 + '1'}])),
    ('expr nested too deeply', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': '(' * 60 + '1' + ')' * 60}])),
    ('expr AST bad node', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': {'op': 'pow', 'args': [1, 2]}}])),
    ('expr AST true', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': True}])),
    ('division by zero at a frame', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': '1 / (time - 0.4)'}])),
    ('empty mapRange input', doc([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': 'mapRange(time, 1, 1, 0, 1)'}])),
    ('zoom driven below zero', doc([{'id': 'z', 'type': 'wiggle', 'target': 'camera.zoom', 'freqHz': 3, 'amp': 5, 'seed': 4}])),
    ('camera on its own anchor', doc([{'id': 'c', 'type': 'expr', 'target': 'camera.position', 'expr': 'value - 0'},
                                      {'id': 'd', 'type': 'link', 'target': 'camera.anchorWorld', 'source': 'camera.position', 'mode': 'replace'}])),
    ('too many modifiers on one property', doc([dict(W, id=f'w{i}', seed=i) for i in range(9)])),
    ('too many modifiers', doc([dict(W, id=f'w{i}', target='bar.transform.opacity', amp=0.1, seed=i) for i in range(65)])),
]
out = []
for name, d in CASES:
    try:
        core.load_scene_from_dict(d) if hasattr(core, 'load_scene_from_dict') else None
        sc_err = None
    except Exception as e:  # noqa: BLE001
        sc_err = str(e)
    if sc_err is None:
        import tempfile
        with tempfile.NamedTemporaryFile('w', suffix='.scene.json', delete=False) as f:
            json.dump(d, f)
        try:
            core.load_scene(f.name)
            sc_err = ''
        except core.SceneError as e:
            sc_err = str(e)
    if not sc_err:
        print('NOT REFUSED:', name)
        continue
    out.append({'name': name, 'doc': d, 'error': sc_err})
(HERE / 'golden' / 'refusals.json').write_text(json.dumps(out, separators=(',', ':')) + '\n')
print(len(out), 'refusals;', len(CASES) - len(out), 'not refused')
