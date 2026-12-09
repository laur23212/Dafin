#!/usr/bin/env python3
"""The native mask kernel (src/core/scene/SceneMaskKernel.cpp, no Qt) against the reference.

  python3 -I tools/scene-ref/test_mask_kernel.py

Builds tests/tools/maskkernel_cli.cpp with g++ (-ffp-contract=off, like the real build), feeds it
the same evaluated masks the reference sees, and requires: outlines to 1e-9 (relative), plane sums
to 1e-9 (relative), every plane value to 1e-9 (absolute). Skipped when there is no C++ compiler.
"""
from __future__ import annotations

import math
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
import scene_masks as M  # noqa: E402

CXX = shutil.which('g++') or shutil.which('clang++')
W, H = 160, 90


def fmt(v):
    return repr(float(v))


def case(masks, Hm, w=W, h=H):
    """masks: dicts as in a scene file (already constants). Returns the CLI's text input."""
    lines = ['mask', f'{w} {h}', ' '.join(fmt(x) for x in np.asarray(Hm, float).reshape(-1)), str(len(masks))]
    for m in masks:
        head = [m['shape'], m.get('mode', 'add'), fmt(m.get('feather', 0)), fmt(m.get('expansion', 0)), fmt(m.get('opacity', 1)),
                '1' if m.get('invert') else '0', fmt(m.get('rotationDeg', 0)), '0' if m.get('enabled') is False else '1']
        if m['shape'] == 'rect':
            tail = [fmt(v) for v in m['box']]
        elif m['shape'] == 'ellipse':
            tail = [fmt(v) for v in m['center']] + [fmt(v) for v in m['radii']]
        else:
            tail = [str(len(m['points']))] + [fmt(c) for p in m['points'] for c in p]
        lines.append(' '.join(head + tail))
    return '\n'.join(lines) + '\n'


@unittest.skipUnless(CXX, 'no C++ compiler')
class Kernel(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = Path(tempfile.mkdtemp(prefix='maskkernel-'))
        cls.exe = cls.tmp / 'maskkernel_cli'
        r = subprocess.run([CXX, '-std=c++17', '-O2', '-ffp-contract=off', '-fno-fast-math', '-I', str(ROOT / 'src'),
                            str(ROOT / 'tests' / 'tools' / 'maskkernel_cli.cpp'),
                            str(ROOT / 'src' / 'core' / 'scene' / 'SceneMaskKernel.cpp'), '-o', str(cls.exe)],
                           capture_output=True, text=True)
        if r.returncode:
            raise RuntimeError(r.stderr)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_native(self, masks, Hm, w=W, h=H):
        plane = self.tmp / 'plane.bin'
        plane.unlink(missing_ok=True)
        r = subprocess.run([str(self.exe), str(plane)], input=case(masks, Hm, w, h), capture_output=True, text=True, check=True)
        out, sums, polys, combined = [], [], [], False
        for line in r.stdout.splitlines():
            t = line.split()
            if t[0] == 'poly':
                n = int(t[1])
                polys.append(np.array([float(x) for x in t[2:]]).reshape(n, 2))
            elif t[0] == 'sum':
                sums.append(float(t[1]))
            elif t[0] == 'combined':
                combined = t[1] == '1'
        return polys, sums, (np.fromfile(plane, dtype=np.float64).reshape(h, w) if combined else None)

    def check(self, masks, Hm=np.eye(3), w=W, h=H):
        polys, sums, plane = self.run_native(masks, Hm, w, h)
        planes, ref_polys, ref_sums = [], [], []
        for m in masks:
            cov, p = M.mask_plane(m, 0, Hm, w, h, poly=True)
            ref_polys.append(p)
            ref_sums.append(float(cov.sum()))
            if m.get('enabled') is not False:
                planes.append((m.get('mode', 'add'), cov, float(m.get('opacity', 1))))
        ref = M.combine(planes)
        for i, (a, b) in enumerate(zip(ref_polys, polys)):
            if a is None:
                self.assertEqual(len(b), 0, f'mask {i}: reference has no outline')
            else:
                self.assertEqual(a.shape, b.shape, f'mask {i}: vertex count')
                self.assertTrue(np.allclose(a, b, rtol=1e-9, atol=1e-9), f'mask {i}: outline differs by {np.abs(a - b).max()}')
        for i, (a, b) in enumerate(zip(ref_sums, sums)):
            self.assertAlmostEqual(a, b, delta=1e-9 * max(1.0, abs(a)), msg=f'mask {i}: plane sum')
        if ref is None:
            self.assertIsNone(plane)
        else:
            self.assertLessEqual(float(np.abs(ref - plane).max()), 1e-9)

    def test_rect_ellipse_and_rotation(self):
        self.check([{'shape': 'rect', 'box': [20.3, 10.1, 100.7, 60.9]}])
        self.check([{'shape': 'rect', 'box': [20, 10, 100, 60], 'rotationDeg': 33.5, 'feather': 6}])
        self.check([{'shape': 'ellipse', 'center': [80, 45], 'radii': [50, 30], 'rotationDeg': -20, 'feather': 10, 'expansion': 5}])

    def test_path_invert_and_winding(self):
        star = [[80 + (40 if k % 2 == 0 else 16) * math.cos(k * math.pi / 5 - math.pi / 2),
                 45 + (40 if k % 2 == 0 else 16) * math.sin(k * math.pi / 5 - math.pi / 2)] for k in range(10)]
        self.check([{'shape': 'path', 'points': star, 'invert': True, 'feather': 3}])
        self.check([{'shape': 'path', 'points': [[10, 10], [150, 80], [150, 10], [10, 80]]}])  # a bow tie (winding +1 / -1)

    def test_expansion_edge_cases(self):
        sq = [[40, 20], [120, 20], [120, 70], [40, 70]]
        self.check([{'shape': 'path', 'points': sq, 'expansion': 8}])
        self.check([{'shape': 'path', 'points': sq[::-1], 'expansion': -8}])
        self.check([{'shape': 'rect', 'box': [40, 20, 120, 70], 'expansion': -30}])  # collapses: empty

    def test_homography_and_clip(self):
        Hp = np.array([[1.2, 0.1, 5.0], [0.05, 1.1, 3.0], [0.0008, 0.0004, 1.0]])
        self.check([{'shape': 'ellipse', 'center': [80, 45], 'radii': [40, 25], 'feather': 8, 'expansion': 3}], Hp)
        behind = np.array([[1.0, 0, 0], [0, 1.0, 0], [0.02, 0, -1.0]])  # W = 0.02 x - 1: x < 75 is behind the plane
        self.check([{'shape': 'rect', 'box': [60, 20, 140, 70]}], behind)
        self.check([{'shape': 'rect', 'box': [5, 5, 40, 40]}], behind)  # fully behind: no outline

    def test_combine_modes_opacity_and_disabled(self):
        self.check([
            {'shape': 'rect', 'box': [20, 10, 140, 80], 'feather': 4},
            {'shape': 'ellipse', 'center': [80, 45], 'radii': [30, 20], 'mode': 'subtract', 'feather': 10, 'opacity': 0.8},
            {'shape': 'rect', 'box': [60, 0, 160, 90], 'mode': 'intersect', 'opacity': 0.6, 'feather': 2},
            {'shape': 'ellipse', 'center': [30, 30], 'radii': [12, 12], 'mode': 'add', 'enabled': False},
            {'shape': 'ellipse', 'center': [120, 60], 'radii': [10, 10], 'mode': 'add', 'invert': True, 'opacity': 0.5}])
        self.check([{'shape': 'rect', 'box': [20, 10, 140, 80], 'enabled': False}])

    def test_large_feather_near_the_border_and_off_canvas_shapes(self):
        self.check([{'shape': 'rect', 'box': [-30, -20, 200, 120], 'feather': 24}])
        self.check([{'shape': 'rect', 'box': [150, 70, 400, 300], 'feather': 12}])
        self.check([{'shape': 'rect', 'box': [300, 300, 400, 400], 'feather': 12}])

    def test_matte_planes(self):
        rng = np.random.default_rng(7)
        a = rng.random((H, W)).astype(np.float32)
        a[rng.random((H, W)) < 0.2] = 0.0
        rgb = rng.random((H, W, 3)).astype(np.float32) * a[:, :, None]
        layer = np.concatenate([rgb, a[:, :, None]], axis=2).astype(np.float32)
        f = self.tmp / 'layer.bin'
        layer.tofile(f)
        for mode in ('alpha', 'luma'):
            for inv in (False, True):
                out = self.tmp / 'matte.bin'
                subprocess.run([str(self.exe), str(out), str(f)], input=f'matte {W} {H} {mode} {int(inv)}\n', text=True, check=True)
                got = np.fromfile(out, dtype=np.float64).reshape(H, W)
                want = M.matte_plane(layer, mode, inv)
                self.assertLessEqual(float(np.abs(got - want).max()), 1e-12, f'{mode} invert={inv}')


if __name__ == '__main__':
    unittest.main(verbosity=1)
