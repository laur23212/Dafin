#!/usr/bin/env python3
"""Tests of the Scene Title v2 shape layer (scene_shapes.py): geometry, refusals, golden contract.

  python3 -I tools/scene-ref/test_shapes.py            # run the tests
  python3 -I tools/scene-ref/test_shapes.py --update   # rewrite shapes/golden (geometry.json + frames)

Tier A: `shapes/golden/geometry.json`, the geometry of every path actor at the golden times (the
native mirror, tests/tst_sceneshapes.cpp, matches it to 1e-9 relative). Tier B: the golden PNG
frames (reference pixels; the native renderer is compared with SSIM >= 0.97 in tst_scenetitle).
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
import scene_shapes as sh  # noqa: E402
from scene_core import SceneError  # noqa: E402

SCENES = HERE / 'shapes' / 'scenes'
GOLDEN = HERE / 'shapes' / 'golden'
FPS = 25
FRAMES = {'01_pen_drawon': [0, 10, 25, 49], '02_radial_burst': [0, 10, 25], '03_grid': [0, 25], '04_trail': [0, 25],
          '05_ripple': [0, 25, 49], '06_offset_merge': [0, 25, 49]}


def load(name):
    return core.load_scene(SCENES / f'{name}.scene.json')


def golden_geometry():
    out = {}
    for name, frames in FRAMES.items():
        out[name] = sh.dump_scene(load(name), [f / FPS for f in frames])
    return out


def path_actor(**kw):
    a = {'id': 'p', 'type': 'path', 'points': [[0, 0], [100, 0]], 'stroke': {'width': 4}}
    a.update(kw)
    return a


def scene_with(actor, version=2):
    d = json.loads((SCENES / '02_radial_burst.scene.json').read_text())
    d['version'] = version
    d['actors'] = [actor]
    return core.load_scene_dict(d) if hasattr(core, 'load_scene_dict') else _from_dict(d)


def _from_dict(d):
    import tempfile
    with tempfile.NamedTemporaryFile('w', suffix='.scene.json', delete=False) as f:
        json.dump(d, f)
    return core.load_scene(f.name)


def close(a, b, tol=1e-9):
    return abs(a - b) <= tol * max(1.0, abs(a))


class Geometry(unittest.TestCase):
    def test_straight_segment_is_two_points(self):
        c = sh.Contour(sh.flatten([([0, 0], [0, 0], [0, 0]), ([10, 0], [0, 0], [0, 0])], False), False)
        self.assertEqual(c.pts.tolist(), [[0, 0], [10, 0]])

    def test_cubic_flatten_step_count_and_ends(self):
        n = [([0, 0], [0, 0], [10, 0]), ([40, 0], [-10, 0], [0, 0])]
        p = sh.flatten(n, False)
        self.assertEqual(len(p), 1 + sh.FLATTEN_STEPS)
        self.assertEqual(p[0].tolist(), [0, 0])
        self.assertTrue(np.allclose(p[-1], [40, 0]))
        self.assertTrue(np.allclose(p[12], [20, 0]))  # t = 1/2 of a symmetric cubic

    def test_closed_contour_does_not_repeat_its_first_point(self):
        sq = sh.flatten([([0, 0], [0, 0], [0, 0]), ([10, 0], [0, 0], [0, 0]), ([10, 10], [0, 0], [0, 0]), ([0, 10], [0, 0], [0, 0])], True)
        self.assertEqual(len(sq), 4)
        self.assertTrue(close(sh.length(sh.Contour(sq, True)), 40))

    def test_circle_length(self):
        L = sh.length(sh.Contour(sh.flatten([(n['p'], n['in'], n['out']) for n in
                      [{'p': [0, -50], 'in': [-27.6142, 0], 'out': [27.6142, 0]}, {'p': [50, 0], 'in': [0, -27.6142], 'out': [0, 27.6142]},
                       {'p': [0, 50], 'in': [27.6142, 0], 'out': [-27.6142, 0]}, {'p': [-50, 0], 'in': [0, 27.6142], 'out': [0, -27.6142]}]], True), True))
        self.assertAlmostEqual(L, 2 * math.pi * 50, delta=0.05)

    def test_trim_open_and_swap(self):
        c = sh.Contour([[0, 0], [100, 0]], False)
        a = sh.trim(c, 0.25, 0.5)
        b = sh.trim(c, 0.5, 0.25)
        self.assertEqual(a[0].pts.tolist(), [[25, 0], [50, 0]])
        self.assertEqual(a[0].pts.tolist(), b[0].pts.tolist())
        self.assertEqual(sh.trim(c, 0.4, 0.4), [])

    def test_trim_closed_wraps_with_offset(self):
        c = sh.Contour([[0, 0], [100, 0], [100, 100], [0, 100]], True)
        parts = sh.trim(c, 0.0, 0.25, 0.9)
        self.assertEqual(len(parts), 2)  # [0.9, 1.0] and [0, 0.15]
        self.assertTrue(close(sum(sh.length(p) for p in parts), 100))
        self.assertTrue(sh.trim(c, 0.0, 1.0, 0.3)[0].closed)

    def test_dash_pattern_and_offset(self):
        c = sh.Contour([[0, 0], [100, 0]], False)
        d = sh.dash(c, [10, 10])
        self.assertEqual([p.pts[0][0] for p in d], [0, 20, 40, 60, 80])
        self.assertEqual([p.pts[-1][0] for p in d], [10, 30, 50, 70, 90])
        d2 = sh.dash(c, [10, 10], 5)  # the pattern starts 5 px earlier: the first dash is cut to 5 px
        self.assertEqual([p.pts[0][0] for p in d2][:2], [0, 15])
        self.assertEqual(d2[0].pts[-1][0], 5)

    def test_dash_refusals(self):
        with self.assertRaises(SceneError):
            sh.dash(sh.Contour([[0, 0], [10, 0]], False), [0, 0])
        with self.assertRaises(SceneError):
            sh.dash(sh.Contour([[0, 0], [1e6, 0]], False), [1, 1])

    def test_offset_square_miter_round_bevel(self):
        sq = sh.Contour([[0, 0], [10, 0], [10, 10], [0, 10]], True)
        m = sh.offset_closed(sq, 2, 'miter')
        self.assertTrue(np.allclose(sorted(m.pts.tolist()), sorted([[-2, -2], [12, -2], [12, 12], [-2, 12]])))
        s = sh.offset_closed(sq, -2, 'miter')
        self.assertTrue(np.allclose(sorted(s.pts.tolist()), sorted([[2, 2], [8, 2], [8, 8], [2, 8]])))
        b = sh.offset_closed(sq, 2, 'bevel')
        self.assertEqual(len(b.pts), 8)
        r = sh.offset_closed(sq, 2, 'round')
        self.assertGreater(len(r.pts), 8)
        self.assertTrue(all(abs(math.hypot(*(p - [0, 0])) - 2) < 1e-9 for p in r.pts if p[0] < 0 and p[1] < 0))
        self.assertTrue(close(abs(sh.signed_area(m.pts)), 14 * 14))

    def test_offset_is_winding_independent(self):
        sq = [[0, 0], [10, 0], [10, 10], [0, 10]]
        a = sh.offset_closed(sh.Contour(sq, True), 3)
        b = sh.offset_closed(sh.Contour(sq[::-1], True), 3)
        self.assertAlmostEqual(abs(sh.signed_area(a.pts)), abs(sh.signed_area(b.pts)))

    def test_offset_miter_limit_falls_back_to_bevel(self):
        spike = sh.Contour([[0, 0], [100, 0], [0, 5]], True)  # a sharp tip
        a = sh.offset_closed(spike, 3, 'miter', 4.0)
        b = sh.offset_closed(spike, 3, 'miter', 100.0)
        self.assertGreater(len(a.pts), len(b.pts))

    def test_repeater_matrices_follow_the_spec(self):
        cp = sh.repeater_copies({'count': 3, 'positionStep': [10, 5], 'rotationStepDeg': 90, 'scaleStep': 0.5, 'opacityStep': -0.5},
                                1.0, (0, 0), 0.0)
        A, t, o = cp[2]  # i = 2: T(20, 10) Rz(180) S(2)
        self.assertTrue(np.allclose(A, [[-2, 0], [0, -2]]))
        self.assertTrue(np.allclose(t, [20, 10]))
        self.assertEqual(o, 0.0)
        self.assertEqual(cp[0][0].tolist(), np.eye(2).tolist())

    def test_repeater_anchor_stays_fixed(self):
        for A, t, _ in sh.repeater_copies({'count': 5, 'rotationStepDeg': 33, 'scaleStep': 0.2}, 1.0, (300, 200), 0.0):
            self.assertTrue(np.allclose(A @ [300, 200] + t, [300, 200]))

    def test_repeater_scale_clamped_at_zero(self):
        cp = sh.repeater_copies({'count': 4, 'scaleStep': -0.5}, 1.0, (0, 0), 0.0)
        self.assertEqual([float(c[0][0, 0]) for c in cp], [1.0, 0.5, 0.0, 0.0])  # never mirrored

    def test_nested_repeaters_make_rows_and_columns(self):
        ch = sh.repeater_chain([{'count': 3, 'positionStep': [10, 0]}, {'count': 2, 'positionStep': [0, 10]}], 1.0, (0, 0), 0.0)
        self.assertEqual([tuple(c[1]) for c in ch], [(0, 0), (10, 0), (20, 0), (0, 10), (10, 10), (20, 10)])


class Refusals(unittest.TestCase):
    def check(self, actor, msg, version=2):
        with self.assertRaises(SceneError) as e:
            scene_with(actor, version)
        self.assertIn(msg, str(e.exception))

    def test_version_1_refuses(self):
        self.check(path_actor(), 'need "version": 2', 1)

    def test_bad_values(self):
        self.check(path_actor(stroke={'cap': 'flat'}), 'stroke.cap')
        self.check(path_actor(operators=[{'type': 'repeater', 'count': 257}]), 'repeater.count')
        self.check(path_actor(operators=[{'type': 'repeater', 'count': 20}, {'type': 'repeater', 'count': 20}]), 'limit is 256')
        self.check(path_actor(operators=[{'type': 'repeater', 'count': 2}, {'type': 'offsetPath', 'amount': 1}], closed=True, points=[[0, 0], [9, 0], [9, 9]]), 'after offsetPath')
        self.check(path_actor(operators=[{'type': 'offsetPath', 'amount': 1}]), 'closed contours')
        self.check(path_actor(operators=[{'type': 'nope'}]), 'unknown operator')
        self.check(path_actor(contours=[{'points': [[0, 0], [1, 1]], 'mode': 'subtract'}]), 'first contour')
        self.check(path_actor(closed=True, points=[[0, 0], [1, 1]]), 'three nodes')
        self.check({'id': 't', 'type': 'rect', 'box': [0, 0, 5, 5], 'color': 'AQUA', 'operators': []}, 'operators belong to path')

    def test_modes_need_merge(self):
        c = [{'closed': True, 'points': [[0, 0], [9, 0], [9, 9]]}, {'closed': True, 'points': [[1, 1], [5, 1], [5, 5]], 'mode': 'subtract'}]
        self.check(path_actor(contours=c), 'mergePaths')


class Pixels(unittest.TestCase):
    def test_merge_boolean_areas(self):
        a = sh.Contour([[10, 10], [50, 10], [50, 50], [10, 50]], True)
        b = sh.Contour([[30, 30], [70, 30], [70, 70], [30, 70]], True, 'intersect')
        for mode, area in (('add', 1600 + 1600 - 400), ('subtract', 1600 - 400), ('intersect', 400), ('exclude', 3200 - 800)):
            b.mode = mode
            acc, *_ = sh.merge_mask([a, b], (0, 0, 80, 80))
            self.assertAlmostEqual(acc.sum() / sh.SS ** 2, area, delta=area * 0.01, msg=mode)

    def test_stroke_widths_and_caps(self):
        W, H = 200, 60
        pts = np.array([[50.0, 30.0], [150.0, 30.0]])

        def area(cap):
            return sh.raster(sh.stroke_polygons(pts, False, 10, cap, 'miter', 4), W, H).sum()
        self.assertAlmostEqual(area('butt'), 1000, delta=10)
        self.assertAlmostEqual(area('square'), 1100, delta=12)
        self.assertAlmostEqual(area('round'), 1000 + math.pi * 25, delta=12)

    def test_fill_even_odd_cuts_holes(self):
        big = np.array([[10.0, 10], [90, 10], [90, 90], [10, 90]])
        small = np.array([[30.0, 30], [70, 30], [70, 70], [30, 70]])
        self.assertAlmostEqual(sh.fill_raster([big, small], 100, 100).sum(), 6400 - 1600, delta=40)

    def test_draw_on_progress_zero_draws_nothing_and_one_everything(self):
        d = json.loads((SCENES / '01_pen_drawon.scene.json').read_text())
        d['actors'] = [x for x in d['actors'] if x['id'] == 'curve']
        r = render.make_renderer(_from_dict(d), [])
        a0, ah, a1 = (r.draw_alpha(t)[:, :, 3].astype(int).sum() for t in (0.0, 0.8, 1.96))
        self.assertEqual(a0, 0)
        self.assertTrue(0 < ah < a1)


class Golden(unittest.TestCase):
    """Tier A: geometry to 1e-9. Tier B: frames, SSIM >= 0.97 per frame (here the same renderer, so 1.0)."""

    def test_geometry_contract(self):
        want = json.loads((GOLDEN / 'geometry.json').read_text())
        got = json.loads(json.dumps(golden_geometry()))
        self.assertEqual(want.keys(), got.keys())

        def cmp(x, y, path):
            if isinstance(x, list):
                self.assertEqual(len(x), len(y), path)
                for i, (p, q) in enumerate(zip(x, y)):
                    cmp(p, q, f'{path}[{i}]')
            elif isinstance(x, dict):
                self.assertEqual(x.keys(), y.keys(), path)
                for k in x:
                    cmp(x[k], y[k], f'{path}.{k}')
            elif isinstance(x, (int, float)) and not isinstance(x, bool):
                self.assertTrue(close(x, y), f'{path}: {x} != {y}')
            else:
                self.assertEqual(x, y, path)
        cmp(want, got, '')

    def test_golden_frames(self):
        man = json.loads((GOLDEN / 'manifest.json').read_text())
        for name, frames in man.items():
            job = render.Job(load(name), [])
            for f in frames:
                png = np.array(render.Image.open(GOLDEN / name / f'{f:04d}.png').convert('RGBA'))
                mine = job.alpha_frame(f)
                self.assertLessEqual(int(np.abs(png.astype(int) - mine.astype(int)).max()), 1, f'{name} {f}')


def update():
    GOLDEN.mkdir(parents=True, exist_ok=True)
    (GOLDEN / 'geometry.json').write_text(json.dumps(golden_geometry(), separators=(',', ':')) + '\n')
    (GOLDEN / 'manifest.json').write_text(json.dumps(FRAMES, indent=1) + '\n')
    for name, frames in FRAMES.items():
        (GOLDEN / name).mkdir(exist_ok=True)
        job = render.Job(load(name), [])
        for f in frames:
            render.Image.fromarray(job.alpha_frame(f)).save(GOLDEN / name / f'{f:04d}.png')
    print('golden updated')


if __name__ == '__main__':
    if '--update' in sys.argv:
        update()
    else:
        unittest.main()
