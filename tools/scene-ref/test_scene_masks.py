#!/usr/bin/env python3
"""Headless tests of the Scene Title v2 masks and track mattes (reference side).

  python3 -I tools/scene-ref/test_scene_masks.py

Geometry, feather, combine and matte tests need no fonts. The render tests need the proofs' fonts
(fonts-noto-core, fonts-noto-extra) like test_scene_ref.py. The native kernel is checked against
this reference by test_mask_kernel.py; the golden scenes by `compare.py masks check`.
"""
from __future__ import annotations

import copy
import json
import math
import sys
import unittest
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import render  # noqa: E402
import scene_core as core  # noqa: E402
import scene_masks as M  # noqa: E402
from scene_core import SceneError  # noqa: E402

MASKS = HERE / 'masks'
W, H = 64, 48
ID = np.eye(3)


def rect(box, **kw):
    return {'id': 'm', 'shape': 'rect', 'box': box, **kw}


class Geometry(unittest.TestCase):
    def test_rect_coverage_is_exact_in_x_and_in_eighths_of_y(self):
        cov = M.mask_plane(rect([10.25, 8, 20.5, 16.125]), 0, ID, W, H)
        self.assertAlmostEqual(cov[10, 10], 0.75, places=12)   # x edge at .25
        self.assertAlmostEqual(cov[10, 20], 0.5, places=12)    # x edge at .5
        self.assertAlmostEqual(cov[10, 15], 1.0, places=12)
        self.assertAlmostEqual(cov[16, 15], 0.125, places=12)  # one of eight sub-scanlines
        self.assertAlmostEqual(float(cov.sum()), (20.5 - 10.25) * (16.125 - 8), places=9)
        self.assertEqual(float(cov[7].sum()), 0.0)

    def test_rotation_keeps_the_area(self):
        a = M.mask_plane(rect([20, 14, 44, 34]), 0, ID, W, H).sum()
        b = M.mask_plane(rect([20, 14, 44, 34], rotationDeg=37), 0, ID, W, H).sum()
        self.assertAlmostEqual(float(a), float(b), delta=0.25)  # sub-scanline sampling in y, exact in x

    def test_ellipse_area(self):
        e = {'id': 'e', 'shape': 'ellipse', 'center': [32, 24], 'radii': [20, 12]}
        area = float(M.mask_plane(e, 0, ID, W, H).sum())
        poly = (M.ELLIPSE_SEGMENTS / 2) * 20 * 12 * math.sin(2 * math.pi / M.ELLIPSE_SEGMENTS)
        self.assertAlmostEqual(area, poly, delta=0.3)
        self.assertAlmostEqual(poly, math.pi * 240, delta=0.2)

    def test_winding_overlap_is_not_cancelled(self):
        bow = {'id': 'p', 'shape': 'path', 'points': [[10, 10], [40, 10], [40, 30], [10, 30]]}
        two = {'id': 'p', 'shape': 'path', 'points': [[10, 10], [40, 10], [40, 30], [10, 30], [10, 10], [40, 10], [40, 30], [10, 30]]}
        self.assertAlmostEqual(float(M.mask_plane(bow, 0, ID, W, H).sum()), 600.0, places=9)
        self.assertAlmostEqual(float(M.mask_plane(two, 0, ID, W, H).sum()), 600.0, places=9)  # winding 2 still counts once

    def test_either_winding_direction_fills(self):
        cw = [[10, 10], [40, 10], [40, 30], [10, 30]]
        a = M.mask_plane({'id': 'p', 'shape': 'path', 'points': cw}, 0, ID, W, H)
        b = M.mask_plane({'id': 'p', 'shape': 'path', 'points': cw[::-1]}, 0, ID, W, H)
        self.assertTrue(np.array_equal(a, b))

    def test_expansion_moves_every_edge(self):
        base = M.mask_plane(rect([20, 14, 44, 34]), 0, ID, W, H).sum()
        grown = M.mask_plane(rect([20, 14, 44, 34], expansion=3), 0, ID, W, H).sum()
        shrunk = M.mask_plane(rect([20, 14, 44, 34], expansion=-3), 0, ID, W, H).sum()
        self.assertAlmostEqual(float(base), 24 * 20, places=9)
        self.assertAlmostEqual(float(grown), 30 * 26, places=9)   # mitred corners stay square
        self.assertAlmostEqual(float(shrunk), 18 * 14, places=9)

    def test_expansion_past_the_middle_is_empty(self):
        self.assertEqual(float(M.mask_plane(rect([20, 14, 44, 34], expansion=-11), 0, ID, W, H).sum()), 0.0)

    def test_feather_keeps_mass_and_is_half_at_the_edge(self):
        sharp = M.mask_plane(rect([20, 14, 44, 34]), 0, ID, W, H)
        soft = M.mask_plane(rect([20, 14, 44, 34], feather=6), 0, ID, W, H)
        self.assertAlmostEqual(float(soft.sum()), float(sharp.sum()), delta=1e-6)
        self.assertAlmostEqual(float(soft[24, 19] + soft[24, 20]), 1.0, delta=1e-3)  # the ramp is odd about the edge
        self.assertLess(float(soft[24, 15]), 0.2)
        self.assertGreater(float(soft[24, 24]), 0.8)

    def test_feather_clamps_at_the_border_instead_of_fading_it(self):
        full = M.mask_plane(rect([-10, -10, W + 10, H + 10], feather=8), 0, ID, W, H)
        self.assertTrue(np.allclose(full, 1.0, atol=1e-12))

    def test_invert_is_the_complement(self):
        a = M.mask_plane(rect([20, 14, 44, 34], feather=4), 0, ID, W, H)
        b = M.mask_plane(rect([20, 14, 44, 34], feather=4, invert=True), 0, ID, W, H)
        self.assertTrue(np.allclose(a + b, 1.0, atol=1e-12))

    def test_projection_divides_and_clips_behind_the_camera(self):
        Hm = np.array([[2.0, 0, 5], [0, 2.0, 7], [0, 0, 1]])
        p = M.project(np.array([[1.0, 1.0], [3.0, 1.0], [3.0, 3.0]]), Hm)
        self.assertTrue(np.allclose(p, [[7, 9], [11, 9], [11, 13]]))
        # W = x - 10: vertices at x < 10.5 are cut at W = W_CLIP
        Hw = np.array([[1.0, 0, 0], [0, 1.0, 0], [1.0, 0, -10.0]])
        q = M.project(np.array([[11.0, 0.0], [20.0, 0.0], [20.0, 5.0], [11.0, 5.0]]), Hw)
        self.assertIsNotNone(q)
        gone = M.project(np.array([[1.0, 0.0], [2.0, 0.0], [2.0, 5.0]]), Hw)
        self.assertIsNone(gone)


class Combine(unittest.TestCase):
    A = np.array([[0.0, 0.0, 1.0, 1.0]])
    B = np.array([[0.0, 1.0, 0.0, 1.0]])

    def test_truth_table_and_order(self):
        add = M.combine([('add', self.A, 1.0), ('add', self.B, 1.0)])
        sub = M.combine([('add', self.A, 1.0), ('subtract', self.B, 1.0)])
        isect = M.combine([('add', self.A, 1.0), ('intersect', self.B, 1.0)])
        self.assertEqual(add.tolist(), [[0, 1, 1, 1]])
        self.assertEqual(sub.tolist(), [[0, 0, 1, 0]])
        self.assertEqual(isect.tolist(), [[0, 0, 0, 1]])
        # order matters: intersect, then add
        self.assertEqual(M.combine([('add', self.A, 1.0), ('intersect', self.B, 1.0), ('add', self.A, 1.0)]).tolist(), [[0, 0, 1, 1]])

    def test_soft_values_follow_the_formulas(self):
        a, b = np.array([[0.5]]), np.array([[0.25]])
        self.assertAlmostEqual(M.combine([('add', a, 1.0), ('add', b, 1.0)]).item(), 0.5 + 0.25 - 0.125)
        self.assertAlmostEqual(M.combine([('add', a, 1.0), ('subtract', b, 1.0)]).item(), 0.5 * 0.75)
        self.assertAlmostEqual(M.combine([('add', a, 1.0), ('intersect', b, 1.0)]).item(), 0.5 * 0.25)

    def test_opacity_zero_has_no_effect_and_the_first_enabled_mask_seeds(self):
        a, b = np.array([[0.5]]), np.array([[0.25]])
        for mode in M.MASK_MODES:
            self.assertAlmostEqual(M.combine([('add', a, 1.0), (mode, b, 0.0)]).item(), 0.5)
        self.assertAlmostEqual(M.combine([('subtract', a, 1.0)]).item(), 0.5)  # seeds whatever its mode says
        self.assertIsNone(M.combine([]))

    def test_disabled_masks_are_skipped(self):
        ms = [rect([10, 10, 30, 30]), {**rect([0, 0, W, H]), 'id': 'off', 'mode': 'subtract', 'enabled': False}]
        plane = M.evaluate(ms, 0, ID, W, H)
        self.assertAlmostEqual(float(plane.sum()), 400.0, places=9)
        self.assertIsNone(M.evaluate([{**ms[0], 'enabled': False}], 0, ID, W, H))


class Tracks(unittest.TestCase):
    def test_nested_tracks_interpolate_per_component(self):
        v = {'keys': [{'t': 0, 'v': [[0, 0], [10, 0], [10, 10]], 'ease': 'linear'}, {'t': 2, 'v': [[10, 10], [20, 10], [20, 20]]}]}
        self.assertEqual(M.value(v, -1), [[0, 0], [10, 0], [10, 10]])
        self.assertEqual(M.value(v, 1), [[5.0, 5.0], [15.0, 5.0], [15.0, 15.0]])
        self.assertEqual(M.value(v, 5), [[10, 10], [20, 10], [20, 20]])

    def test_mask_key_times_extend_the_hold_rule(self):
        a = {'id': 'x', 'type': 'rect', 'masks': [rect([0, 0, 1, 1], feather={'keys': [{'t': 0, 'v': 0}, {'t': 1.5, 'v': 9}]})]}
        self.assertEqual(M.key_times(a), [0.0, 1.5])


class Validation(unittest.TestCase):
    def raw(self, name='01_iris_feather'):
        return json.loads((MASKS / 'scenes' / f'{name}.scene.json').read_text(encoding='utf-8'))

    def test_the_golden_scenes_load(self):
        for p in sorted((MASKS / 'scenes').glob('*.scene.json')):
            core.load_scene(json.loads(p.read_text(encoding='utf-8')))

    def test_refusals(self):
        def plate(r):
            return next(a for a in r['actors'] if a['id'] == 'plate')
        cases = (
            (lambda r: r.update(version=1), 'v2 keys in version 1'),
            (lambda r: plate(r)['masks'][0].update(mode='subtract'), 'first mask must be add'),
            (lambda r: plate(r)['masks'][0].update(shape='star'), 'shape'),
            (lambda r: plate(r)['masks'][0].update(wobble=1), 'unknown key'),
            (lambda r: plate(r)['masks'][0].pop('center'), 'missing center'),
            (lambda r: plate(r)['masks'][0].update(box=[0, 0, 1, 1]), 'box on an ellipse'),
            (lambda r: plate(r)['masks'][0].update(radii=[0, 10]), 'zero radius'),
            (lambda r: plate(r)['masks'][0].update(feather=-1), 'negative feather'),
            (lambda r: plate(r)['masks'][0].update(opacity=1.5), 'opacity'),
            (lambda r: plate(r)['masks'][0].update(invert='yes'), 'invert type'),
            (lambda r: plate(r)['masks'][0].update(feather=float('nan')), 'non finite'),
            (lambda r: plate(r)['masks'].append(dict(plate(r)['masks'][0])), 'duplicate id'),
            (lambda r: plate(r).update(masks={}), 'masks not a list'),
            (lambda r: plate(r)['masks'].__setitem__(0, {'id': 'p', 'shape': 'path', 'points': [[0, 0], [1, 1]]}), 'two points'),
            (lambda r: plate(r)['masks'].__setitem__(0, {'id': 'p', 'shape': 'path', 'points': {'keys': [
                {'t': 0, 'v': [[0, 0], [9, 0], [9, 9]]}, {'t': 1, 'v': [[0, 0], [9, 0], [9, 9], [0, 9]]}]}}), 'point counts differ'),
            (lambda r: plate(r).update(matte={'source': 'ghost'}), 'missing source'),
            (lambda r: plate(r).update(matte={'source': 'plate'}), 'own matte'),
            (lambda r: plate(r).update(matte={'source': 'bar', 'mode': 'gamma'}), 'matte mode'),
            (lambda r: plate(r).update(matte={'source': 'bar', 'extra': 1}), 'matte key'),
            (lambda r: plate(r).update(matte={'source': 'camera'}), 'camera as matte'),
            (lambda r: next(a for a in r['actors'] if a['id'] == 'bar').update(matte={'source': 'plate'}) or
             plate(r).update(matte={'source': 'bar'}), 'matte cycle'),
            (lambda r: next(a for a in r['actors'] if a['id'] == 'camera').update(masks=[]), 'masks on a camera'),
        )
        for mutate, msg in cases:
            r = copy.deepcopy(self.raw()); mutate(r)
            with self.assertRaises(SceneError, msg=msg):
                core.load_scene(r)

    def test_group_children_cannot_carry_masks_or_be_a_matte_source(self):
        r = self.raw('03_matte_modes')
        g = next(a for a in r['actors'] if a['id'] == 'src3')
        bad = copy.deepcopy(r)
        next(a for a in bad['actors'] if a['id'] == 'src3')['children'][0]['masks'] = [rect([0, 0, 9, 9])]
        with self.assertRaises(SceneError):
            core.load_scene(bad)
        bad = copy.deepcopy(r)
        next(a for a in bad['actors'] if a['id'] == 'tgt3')['matte']['source'] = g['children'][0]['id']
        with self.assertRaises(SceneError):
            core.load_scene(bad)

    def test_matte_on_a_v1_profile_scene_is_refused(self):
        r = self.raw()
        r['render']['profile'] = 'mask1x'
        with self.assertRaises(SceneError):
            core.load_scene(r)


class Matte(unittest.TestCase):
    def layer(self, rgba):
        return np.array([[rgba]], dtype=np.float32)

    def test_alpha_and_inverse(self):
        L = self.layer([0.3, 0.3, 0.3, 0.6])
        self.assertAlmostEqual(float(M.matte_plane(L, 'alpha', False)[0, 0]), 0.6, places=6)
        self.assertAlmostEqual(float(M.matte_plane(L, 'alpha', True)[0, 0]), 0.4, places=6)

    def test_luma_is_alpha_times_rec709_of_the_straight_colour(self):
        straight = (0.8, 0.4, 0.2)
        a = 0.5
        L = self.layer([c * a for c in straight] + [a])
        want = a * (0.2126 * 0.8 + 0.7152 * 0.4 + 0.0722 * 0.2)
        self.assertAlmostEqual(float(M.matte_plane(L, 'luma', False)[0, 0]), want, places=6)
        self.assertAlmostEqual(float(M.matte_plane(L, 'luma', True)[0, 0]), 1 - want, places=6)

    def test_zero_alpha_gives_zero_luma_and_one_when_inverted(self):
        L = self.layer([0.0, 0.0, 0.0, 0.0])
        self.assertEqual(float(M.matte_plane(L, 'luma', False)[0, 0]), 0.0)
        self.assertEqual(float(M.matte_plane(L, 'luma', True)[0, 0]), 1.0)


class Render(unittest.TestCase):
    """Whole-frame behaviour (needs the proofs' fonts for the title text)."""

    def frame(self, raw, i=0):
        return render.Job(core.load_scene(raw)).alpha_frame(i)

    def setUp(self):
        try:
            self.base = json.loads((MASKS / 'scenes' / '02_combine_modes.scene.json').read_text(encoding='utf-8'))
            self.base['actors'] = [a for a in self.base['actors'] if a['id'] in ('camera', 'plate')]
            for a in self.base['actors']:
                a.pop('masks', None)
            self.base['actors'][1]['box'] = [400, 330, 1519, 749]
        except Exception as e:  # pragma: no cover
            self.skipTest(str(e))

    def test_a_full_canvas_mask_changes_nothing(self):
        plain = self.frame(self.base)
        masked = copy.deepcopy(self.base)
        masked['actors'][1]['masks'] = [rect([-50, -50, 2000, 1200])]
        diff = np.abs(plain.astype(int) - self.frame(masked).astype(int))
        self.assertLessEqual(int(diff.max()), 1)

    def test_an_empty_mask_list_changes_nothing_bitwise(self):
        plain = self.frame(self.base)
        masked = copy.deepcopy(self.base)
        masked['actors'][1]['masks'] = []
        self.assertTrue(np.array_equal(plain, self.frame(masked)))

    def test_a_mask_cuts_the_actor_to_its_shape(self):
        masked = copy.deepcopy(self.base)
        masked['actors'][1]['masks'] = [rect([500, 400, 900, 600])]
        f = self.frame(masked)
        self.assertEqual(int(f[500, 700, 3]), 230)   # inside: the plate's own alpha
        self.assertEqual(int(f[500, 450, 3]), 0)     # outside the mask, inside the plate
        self.assertEqual(int(f[350, 700, 3]), 0)

    def test_the_matte_source_is_hidden_unless_asked_otherwise(self):
        raw = copy.deepcopy(self.base)
        raw['actors'] = [raw['actors'][0], {'id': 'src', 'type': 'rect', 'box': [100, 100, 500, 300], 'color': 'WHITE'},
                         {'id': 'tgt', 'type': 'rect', 'box': [300, 200, 900, 600], 'color': 'AQUA',
                          'matte': {'source': 'src', 'mode': 'alpha'}}]
        f = self.frame(raw)
        self.assertEqual(int(f[150, 150, 3]), 0)    # the source itself is not drawn
        self.assertEqual(int(f[250, 400, 3]), 255)  # target where the source is
        self.assertEqual(int(f[500, 700, 3]), 0)    # target outside the source
        raw['actors'][2]['matte']['hideSource'] = False
        g = self.frame(raw)
        self.assertEqual(int(g[150, 150, 3]), 255)

    def test_inverted_alpha_matte_shows_the_rest(self):
        raw = copy.deepcopy(self.base)
        raw['actors'] = [raw['actors'][0], {'id': 'src', 'type': 'rect', 'box': [100, 100, 500, 300], 'color': 'WHITE'},
                         {'id': 'tgt', 'type': 'rect', 'box': [300, 200, 900, 600], 'color': 'AQUA',
                          'matte': {'source': 'src', 'mode': 'alpha', 'invert': True}}]
        f = self.frame(raw)
        self.assertEqual(int(f[250, 400, 3]), 0)
        self.assertEqual(int(f[500, 700, 3]), 255)

    def test_a_disabled_matte_is_ignored_and_the_source_is_drawn(self):
        raw = copy.deepcopy(self.base)
        raw['actors'] = [raw['actors'][0], {'id': 'src', 'type': 'rect', 'box': [100, 100, 500, 300], 'color': 'WHITE'},
                         {'id': 'tgt', 'type': 'rect', 'box': [300, 200, 900, 600], 'color': 'AQUA',
                          'matte': {'source': 'src', 'enabled': False}}]
        f = self.frame(raw)
        self.assertEqual(int(f[150, 150, 3]), 255)
        self.assertEqual(int(f[500, 700, 3]), 255)

    def test_masks_follow_the_camera_projection(self):
        raw = copy.deepcopy(self.base)
        raw['actors'][1]['masks'] = [rect([600, 400, 800, 500])]
        raw['actors'][1]['depthPx'] = 960
        cam = raw['actors'][0]
        cam['zoom'] = 1.0
        f = self.frame(raw)
        ys, xs = np.nonzero(f[:, :, 3])
        # depth 960 at camera distance 1920: scale 1920 / (1920 + 960) = 2/3 about the principal point
        s = 1920 / (1920 + 960)
        self.assertAlmostEqual(xs.min(), 960 + (600 - 960) * s, delta=1.0)
        self.assertAlmostEqual(xs.max() + 1, 960 + (800 - 960) * s, delta=1.0)
        self.assertAlmostEqual(ys.min(), 540 + (400 - 540) * s, delta=1.0)

    def test_the_mask_contract_lists_outlines_and_sums(self):
        raw = copy.deepcopy(self.base)
        raw['actors'][1]['masks'] = [rect([500, 400, 900, 600], feather=4)]
        job = render.Job(core.load_scene(raw))
        c = job.mask_contract(0)
        self.assertEqual(len(c), 1)
        m = c[0]['plate']['masks'][0]
        self.assertEqual(m['id'], 'm')
        self.assertEqual(len(m['poly']), 4)
        self.assertAlmostEqual(m['sum'], 400 * 200, delta=1e-3)


if __name__ == '__main__':
    unittest.main(verbosity=1)
