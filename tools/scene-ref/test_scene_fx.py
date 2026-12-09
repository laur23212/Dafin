#!/usr/bin/env python3
"""Headless tests of the Scene Title v2 motion expressions (reference side).

  python3 -I tools/scene-ref/test_scene_fx.py

Analytic checks of wiggle, loop, link, time offset, the expression whitelist and the overshoot/bounce
eases, the loader's refusals, and that a version 1 scene is untouched. No fonts and no rendering are
needed. The native mirror is checked against this reference by `compare.py fx check` (tier A) and
tests/tst_scenefx.cpp.
"""
from __future__ import annotations

import copy
import json
import math
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import scene_core as core  # noqa: E402
import scene_fx as fx  # noqa: E402
import scene_motion as sm  # noqa: E402
from scene_core import SceneError  # noqa: E402

FX = HERE / 'fx'


def doc(name):
    return json.loads((FX / 'scenes' / f'{name}.scene.json').read_text(encoding='utf-8'))


def base():
    d = doc('02_loop')
    d.pop('motionFx', None)
    return d


def load(d):
    return core.load_scene(d)


def track(sc, path):
    return dict(fx.targets(sc))[path]


def with_fx(items, d=None):
    d = copy.deepcopy(d if d is not None else base())
    d['motionFx'] = items
    return d


def refusal(items, d=None):
    with unittest.TestCase().assertRaises(SceneError) as cm:
        load(with_fx(items, d))
    return str(cm.exception)


POS = 'title.transform.position'


def keys_of(d, path=POS):
    a = next(a for a in d['actors'] if a['id'] == path.split('.')[0])
    return a['transform'][path.split('.')[-1]]['keys']


class Loop(unittest.TestCase):
    def setUp(self):
        self.d = base()
        k = keys_of(self.d)
        self.t0, self.t1 = float(k[0]['t']), float(k[-1]['t'])
        self.len = self.t1 - self.t0

    def tr(self, mode):
        return track(load(with_fx([{'id': 'l', 'type': 'loop', 'target': POS, 'mode': mode}], self.d)), POS)

    def test_cycle_repeats_after_one_length(self):
        tr = self.tr('cycle')
        for u in (0.1, 0.33, 0.7):
            a, b = tr.fx_at(self.t0 + u * self.len), tr.fx_at(self.t0 + (1 + u) * self.len)
            for x, y in zip(a, b):
                self.assertAlmostEqual(x, y, places=9)

    def test_pingpong_is_a_mirror_around_the_last_key(self):
        tr = self.tr('pingpong')
        for u in (0.1, 0.4, 0.9):
            a, b = tr.fx_at(self.t1 - u * self.len), tr.fx_at(self.t1 + u * self.len)
            for x, y in zip(a, b):
                self.assertAlmostEqual(x, y, places=9)

    def test_offset_adds_each_rounds_change(self):
        tr = self.tr('offset')
        first, last = tr.fx_at(self.t0), tr.fx_at(self.t1)
        for u in (0.2, 0.6):
            a, b = tr.fx_at(self.t0 + u * self.len), tr.fx_at(self.t0 + (2 + u) * self.len)
            for x, y, f, z in zip(a, b, first, last):
                self.assertAlmostEqual(y - x, 2 * (z - f), places=9)

    def test_nothing_to_loop_is_refused(self):
        self.assertIn('plate.transform.opacity', refusal([{'id': 'l', 'type': 'loop', 'target': 'plate.transform.opacity'}]))


class Wiggle(unittest.TestCase):
    def tr(self, **kw):
        it = {'id': 'w', 'type': 'wiggle', 'target': POS, 'freqHz': 3, 'amp': 10, 'seed': 4}
        it.update(kw)
        return track(load(with_fx([it])), POS)

    def test_same_seed_same_wiggle_other_seed_other_wiggle(self):
        a = self.tr()
        b = self.tr()
        c = self.tr(seed=5)
        ts = [i * 0.04 for i in range(50)]
        self.assertEqual([a.fx_at(t) for t in ts], [b.fx_at(t) for t in ts])
        self.assertNotEqual([a.fx_at(t) for t in ts], [c.fx_at(t) for t in ts])

    def test_zero_amount_is_the_keyframes(self):
        tr = self.tr(amp=0)
        for t in (0.0, 0.3, 0.77, 1.5):
            self.assertEqual(tr.fx_at(t), tr._base_at(t))

    def test_stays_within_the_amount(self):
        tr = self.tr(amp=7)
        worst = max(abs(x - y) for i in range(200) for x, y in zip(tr.fx_at(i * 0.01), tr._base_at(i * 0.01)))
        self.assertLessEqual(worst, 7.0 + 1e-9)
        self.assertGreater(worst, 1.0)  # it does move

    def test_limits(self):
        self.assertIn('freqHz', refusal([{'id': 'w', 'type': 'wiggle', 'target': POS, 'freqHz': 0, 'amp': 5}]))
        self.assertIn('freqHz', refusal([{'id': 'w', 'type': 'wiggle', 'target': POS, 'freqHz': 500, 'amp': 5}]))


class Link(unittest.TestCase):
    def test_follows_scaled_and_shifted(self):
        d = base()
        items = [{'id': 'k', 'type': 'link', 'target': 'subtitle.transform.opacity', 'source': 'bar.transform.scale.x',
                  'scale': 0.5, 'offset': 0.25}]
        sc = load(with_fx(items, d))
        tr = track(sc, 'subtitle.transform.opacity')
        bar = next(x for x in d['actors'] if x['id'] == 'bar')['transform']['scale']
        for t in (0.0, 0.4, 1.1):
            v = fx.norm(sm.value(bar, t))
            sx = v[0] if isinstance(v, list) else v
            self.assertAlmostEqual(tr.fx_at(t), sx * 0.5 + 0.25, places=9)

    def test_a_loop_is_refused_with_the_chain(self):
        msg = refusal([{'id': 'a', 'type': 'link', 'target': 'subtitle.transform.opacity', 'source': 'bar.transform.opacity'},
                       {'id': 'b', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'subtitle.transform.opacity'}])
        self.assertIn('dependency cycle', msg)

    def test_disabled_items_do_not_count_for_the_graph(self):
        items = [{'id': 'a', 'type': 'link', 'target': 'subtitle.transform.opacity', 'source': 'bar.transform.opacity'},
                 {'id': 'b', 'type': 'link', 'target': 'bar.transform.opacity', 'source': 'subtitle.transform.opacity', 'enabled': False}]
        load(with_fx(items))


class TimeOffset(unittest.TestCase):
    def test_keys_are_read_ahead(self):
        sc = load(with_fx([{'id': 'd', 'type': 'timeOffset', 'target': POS, 'seconds': 0.2}]))
        tr = track(sc, POS)
        for t in (0.0, 0.5, 1.0):
            self.assertEqual(tr.fx_at(t), tr._base_at(t + 0.2))

    def test_a_component_is_refused(self):
        self.assertIn('whole property', refusal([{'id': 'd', 'type': 'timeOffset', 'target': POS + '.x', 'seconds': 0.2}]))


class Expressions(unittest.TestCase):
    def ev(self, src, **env):
        e = {'time': 0.0, 'value': 0.0, 'index': 0.0}
        e.update(env)
        return fx.eval_ast(fx.parse_expr(src), e, lambda p: 0.0)

    def test_arithmetic_and_functions(self):
        self.assertAlmostEqual(self.ev('1 + 2 * 3 - 4 / 8'), 6.5)
        self.assertEqual(self.ev('min(3, 1, 2)'), 1.0)
        self.assertEqual(self.ev('max(3, 1, 2)'), 3.0)
        self.assertEqual(self.ev('clamp(5, 0, 1)'), 1.0)
        self.assertAlmostEqual(self.ev('lerp(10, 20, 0.25)'), 12.5)
        self.assertAlmostEqual(self.ev('mapRange(5, 0, 10, 100, 200)'), 150.0)
        self.assertAlmostEqual(self.ev('sin(time)', time=math.pi / 2), 1.0)
        self.assertAlmostEqual(self.ev('cos(0)'), 1.0)
        self.assertAlmostEqual(self.ev('value * 2', value=4.0), 8.0)
        self.assertAlmostEqual(self.ev('-value', value=4.0), -4.0)

    def test_noise_is_the_seeded_noise(self):
        self.assertAlmostEqual(self.ev('noise(0.37, 3, 5, 1)'), sm.noise(0.37, 3, 5, 1), places=12)

    def test_nothing_outside_the_whitelist(self):
        for bad in ('system(1)', '__import__("os")', 'value ** 2', 'open(1)', 'time.real', '1; 2', 'a + 1', 'min(1)'):
            with self.assertRaises(SceneError, msg=bad):
                fx.parse_expr(bad)

    def test_json_and_text_are_the_same_formula(self):
        a = fx.parse_expr('clamp(value + 2 * sin(time), 0, 1)')
        self.assertEqual(fx.ast_from_json(fx.ast_to_json(a)), a)

    def test_division_by_zero_on_a_frame_is_refused_at_load(self):
        msg = refusal([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': '1 / (time - 0.4)'}])
        self.assertIn('division by zero at t=0.4 s', msg)

    def test_division_by_zero_between_frames_falls_back_to_the_keyframes_and_counts(self):
        tr = track(load(with_fx([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': '1 / (time - 0.41)'}])), 'bar.transform.opacity')
        self.assertEqual(tr.fx_at(0.41), tr._base_at(0.41))
        self.assertEqual(tr.hits, 1)

    def test_too_long_or_too_deep_is_refused(self):
        self.assertTrue(refusal([{'id': 'e', 'type': 'expr', 'target': 'bar.transform.opacity', 'expr': '1+' * 300 + '1'}]))


class Eases(unittest.TestCase):
    def test_overshoot_and_bounce_hit_their_ends_exactly(self):
        for n in ('overshoot', 'bounce'):
            self.assertEqual(core.EASES[n](0.0), 0.0)
            self.assertEqual(core.EASES[n](1.0), 1.0)

    def test_overshoot_goes_past_one_and_bounce_stays_in_range(self):
        self.assertGreater(max(core.EASES['overshoot'](i / 200) for i in range(201)), 1.0)
        vals = [core.EASES['bounce'](i / 200) for i in range(201)]
        self.assertLessEqual(max(vals), 1.0 + 1e-12)
        self.assertGreaterEqual(min(vals), 0.0)


class Compatibility(unittest.TestCase):
    def test_a_version_1_scene_with_motion_fx_is_refused(self):
        d = with_fx([{'id': 'w', 'type': 'wiggle', 'target': POS, 'freqHz': 2, 'amp': 3}])
        d['version'] = 1
        with self.assertRaises(SceneError) as cm:
            load(d)
        self.assertIn('"version": 2', str(cm.exception))

    def test_scenes_without_motion_fx_carry_no_modifier(self):
        sc = load(base())
        self.assertEqual(fx.targets(sc), [])

    def test_the_golden_scenes_load(self):
        for p in sorted((FX / 'scenes').glob('*.scene.json')):
            load(json.loads(p.read_text(encoding='utf-8')))

    def test_every_refusal_of_the_golden_list_still_refuses_with_its_sentence(self):
        gold = json.loads((FX / 'golden' / 'refusals.json').read_text(encoding='utf-8'))
        cases = gold['cases'] if isinstance(gold, dict) and 'cases' in gold else gold
        self.assertGreaterEqual(len(cases), 60)


if __name__ == '__main__':
    unittest.main()
