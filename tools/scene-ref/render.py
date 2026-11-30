#!/usr/bin/env python3
"""Reference renderer for Scene Title v1 (docs/scene-titles.md). PIL + numpy + OpenCV only.

It reproduces the maths of the approved ChatGPT title scripts, so a scene ported from one of them
renders the same pixels the script did. Outputs: PNG frames with alpha, and an MP4 preview over
the proof's own background (BASE gradient or the proof's background video).

  python3 render.py render scene.json --out out/ [--frames 0,10,20] [--no-mp4] [--param k=v]
  python3 render.py anchor --profile sprite2x --font F.ttf --size 26 --text "STEP" --at 352 291
  python3 render.py validate scene.json
"""
from __future__ import annotations

import argparse
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
from functools import lru_cache
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import scene_core as core  # noqa: E402
from scene_core import SceneError, legacy_round, pil_pen_px  # noqa: E402

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SS = 2  # sprite2x supersampling factor

# ----------------------------------------------------------------------------------------------
# Fonts: a scene names files, never bundles them. Looked up in --font-dir, the repo's
# title-fonts/ and the usual system folders.

# System folders come before the repo's title-fonts/: the approved proofs were drawn with the
# Debian/Ubuntu packages (fonts-noto-core, fonts-noto-extra, fonts-inter), and a file of the same
# name in title-fonts/ can be a different cut (NotoSerif-Regular.ttf is). A "sha256" in the
# scene's font entry picks the exact file.
FONT_DIRS = [Path('/usr/share/fonts'), Path('/usr/local/share/fonts'), Path.home() / '.fonts',
             Path.home() / '.local/share/fonts', REPO / 'title-fonts', REPO / 'scene-fonts']


@lru_cache(maxsize=None)
def _font_index(dirs: tuple) -> dict:
    idx = {}
    for d in dirs:
        d = Path(d)
        if not d.is_dir():
            continue
        for root, _, files in sorted(os.walk(d)):
            for f in sorted(files):
                if f.lower().endswith(('.ttf', '.otf', '.ttc')):
                    idx.setdefault(f, []).append(str(Path(root) / f))
    return idx


@lru_cache(maxsize=None)
def _sha256(path: str) -> str:
    import hashlib
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def font_path(sc, key: str, extra_dirs=()) -> str:
    spec = sc.raw.get('fonts', {}).get(key)
    if spec is None:
        raise SceneError(f'unknown font key {key!r}')
    name = spec['file']
    cands = [name] if os.path.isabs(name) and os.path.exists(name) else \
        _font_index(tuple(str(d) for d in (*extra_dirs, *FONT_DIRS))).get(name, [])
    if not cands:
        raise SceneError(f'font file {name} ({spec.get("family")}) not found; pass --font-dir'
                         + (f' (package: {spec["package"]})' if spec.get('package') else ''))
    want = spec.get('sha256')
    if want:
        for c in cands:
            if _sha256(c) == want:
                return c
        raise SceneError(f'font {name}: no file with sha256 {want[:12]}… (found {len(cands)} other cut(s));'
                         + (f' install {spec["package"]}' if spec.get('package') else ' pass --font-dir'))
    return cands[0]


def group_ss(g) -> int:
    """A flattened group's supersampling: "ss" (Smart Keycaps) or its older spelling "supersample"
    (the Stage13C/14 ports), one meaning; 2 when neither is set."""
    return int(g.get('ss', g.get('supersample', SS)))


@lru_cache(maxsize=256)
def _truetype(path: str, size: int, raqm: bool):
    if raqm:
        return ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.RAQM)
    return ImageFont.truetype(path, size)


# ----------------------------------------------------------------------------------------------
# Backgrounds

def base_matte(w=1920, h=1080, dark=(9, 12, 17)):
    """The BASE matte of the Stage13+ proofs (frozen_stage13_approved_renderer_reference.py)."""
    out = np.zeros((h, w, 3), np.uint8)
    y = np.linspace(0, 1, h, dtype=np.float32)[:, None, None]
    x = np.linspace(0, 1, w, dtype=np.float32)[None, :, None]
    colors = np.array([dark], np.float32)
    out[:] = np.uint8(np.clip(colors + 7.2 * x + 3.2 * (1 - y), 0, 255))
    return out


def matte_for(sc, mix_color):
    """The preview matte of a scene: the BASE gradient, or a flat colour ({"kind": "solid", "color": [r,g,b]})."""
    bg = sc.raw.get('preview', {}).get('background', {'kind': 'base'})
    if bg.get('kind') == 'solid':
        out = np.empty((sc.height, sc.width, 3), np.uint8)
        out[:] = core.parse_color(bg['color'], sc.palette)[:3]
        return out
    return base_matte(sc.width, sc.height, mix_color)


# ----------------------------------------------------------------------------------------------
# sprite2x profile: Stage13/14/15 maths. Text and rounded shapes are drawn at 2x in PIL, reduced
# with Lanczos, and laid on the frame with an opacity, an integer offset and a horizontal wipe.

class Sprite:
    def __init__(self, img: Image.Image):
        rgba = np.array(img.convert('RGBA'))
        self.rgb = rgba[:, :, :3].astype(np.float32)
        self.alpha = rgba[:, :, 3:4].astype(np.float32) / 255.
        self.w, self.h = img.size

    def _clip(self, W, H, xy, dx, dy, wipe):
        xx, yy = int(round(xy[0] + dx)), int(round(xy[1] + dy))
        limit = int(round(self.w * min(1, wipe)))
        x0 = max(0, xx); y0 = max(0, yy); x1 = min(W, xx + limit); y1 = min(H, yy + self.h)
        if x1 <= x0 or y1 <= y0:
            return None
        return x0, y0, x1, y1, x0 - xx, y0 - yy, x1 - xx, y1 - yy

    def draw(self, canvas, xy, opacity=1, dx=0, dy=0, wipe=1):
        """Exactly Sprite.draw of the frozen Stage13 renderer (direct RGB, truncating)."""
        if opacity <= 0 or wipe <= 0:
            return
        H, W = canvas.shape[:2]
        c = self._clip(W, H, xy, dx, dy, wipe)
        if not c:
            return
        x0, y0, x1, y1, sx0, sy0, sx1, sy1 = c
        mask = self.alpha[sy0:sy1, sx0:sx1] * opacity
        canvas[y0:y1, x0:x1] = np.uint8(np.clip(canvas[y0:y1, x0:x1] * (1 - mask) + self.rgb[sy0:sy1, sx0:sx1] * mask, 0, 255))

    def draw_premul(self, acc, xy, opacity=1, dx=0, dy=0, wipe=1):
        """Same placement, true alpha: acc is float32 premultiplied RGBA in 0..1."""
        if opacity <= 0 or wipe <= 0:
            return
        H, W = acc.shape[:2]
        c = self._clip(W, H, xy, dx, dy, wipe)
        if not c:
            return
        x0, y0, x1, y1, sx0, sy0, sx1, sy1 = c
        a = self.alpha[sy0:sy1, sx0:sx1] * opacity
        src = np.concatenate([self.rgb[sy0:sy1, sx0:sx1] / 255. * a, a], axis=2)
        acc[y0:y1, x0:x1] = src + acc[y0:y1, x0:x1] * (1 - a)


def _rgba(color, alpha=255):
    return (*color[:3], color[3] if len(color) == 4 else alpha)


class Sprite2x:
    """Renders resolved actors the way the Stage13+ scripts did."""

    LINE_OPACITY = 'mixWith'  # direct RGB has no alpha: the scripts mixed the colour with DARK

    def __init__(self, sc, font_dirs=()):
        self.sc, self.font_dirs = sc, font_dirs
        self.cache = {}
        r = sc.raw.get('render', {})
        self.mix_color = core.parse_color(r.get('mixColor', [9, 12, 17]), sc.palette)
        if sc.keycap_blocks:
            import keycaps
            keycaps.layout(sc, self.ink)
        self.layout()  # C10: fitBox / after, once the fonts are known

    # -- measured layout ----------------------------------------------------------------------
    # "fitBox" (flattened group): width = max(min, ceil(width of the target child's text + 2*padX)).
    # "after"  (group or text): x = right edge of the target + gap. The right edge of a text is its
    # pen x plus its advance, rounded to whole px; of a group, its x plus its (fitted) width.
    # Both are resolved once, here, in dependency order, because they need the fonts.

    def advance(self, a):
        ss = int(a.get('ss', SS))
        return legacy_round(self.font(a['font'], a['size'], ss).getlength(a['text']) / ss)

    def layout(self):
        by_id = {a['id']: a for a in self.sc.actors}
        done, busy = set(), set()

        def right_edge(t):
            if t['type'] == 'text':
                return t['at']['baseline'][0] + self.advance(t)
            if t['type'] == 'group' and 'size' in t:
                return t['at'][0] + t['size'][0]
            raise SceneError(f'{t["id"]}: has no width to place something after')

        def visit(a):
            if a['id'] in done:
                return
            if a['id'] in busy:
                raise SceneError(f'{a["id"]}: fitBox/after cycle')
            busy.add(a['id'])
            fb = a.get('fitBox')
            if fb:
                if a['type'] != 'group' or not a.get('flatten'):
                    raise SceneError(f'{a["id"]}: fitBox belongs on a flattened group')
                kid = by_id.get(fb['actor'])
                if kid is None or kid.get('_parent') != a['id'] or kid['type'] != 'text':
                    raise SceneError(f'{a["id"]}: fitBox must name a text child of the group')
                ss = group_ss(a)
                bb = ImageDraw.Draw(Image.new('RGBA', (1, 1))).textbbox((0, 0), kid['text'], font=self.font(kid['font'], kid['size'], ss))
                w = math.ceil((bb[2] - bb[0]) / ss + 2 * fb.get('padX', 0))
                a['size'] = [max(int(fb.get('min', 0)), w), a['size'][1]]
            af = a.get('after')
            if af:
                tgt = by_id.get(af['actor'])
                if tgt is None:
                    raise SceneError(f'{a["id"]}: after unknown actor {af["actor"]!r}')
                visit(tgt)
                x = right_edge(tgt) + af.get('gap', 0)
                if a['type'] == 'group':
                    a['at'] = [x, a['at'][1]]
                elif a['type'] == 'text':
                    a['at'] = {'baseline': [x, a['at']['baseline'][1]]}
                else:
                    raise SceneError(f'{a["id"]}: after is for groups and texts')
            busy.discard(a['id']); done.add(a['id'])

        for a in self.sc.actors:
            visit(a)

    # -- text ---------------------------------------------------------------------------------
    def font(self, key, size, ss=SS):
        return _truetype(font_path(self.sc, key, self.font_dirs), int(size) * ss, False)

    def ink(self, font_key, px, text):
        """Ink box of `text` at exactly `px` pixels, relative to the baseline origin (PIL getbbox, anchor ls)."""
        return _truetype(font_path(self.sc, font_key, self.font_dirs), int(px), False).getbbox(text, anchor='ls')

    TEXT_PAD_1X = 4  # sprite1x: the pen sits this many px inside the sprite (as the Stage12 Label did)

    def text_sprite(self, a):
        ss = int(a.get('ss', SS))
        if ss not in (1, 2):
            raise SceneError(f'{a["id"]}: text "ss" must be 1 or 2')
        key = ('text', a['text'], a['font'], a['size'], tuple(self.color(a)), ss)
        if key not in self.cache:
            f = self.font(a['font'], a['size'], ss)
            value = a['text']
            box = f.getbbox(value)
            if ss == 1:
                # sprite1x (Stage11/12): drawn once at 1x with PIL's "la" anchor, no reduction.
                pad = self.TEXT_PAD_1X
                cv = Image.new('RGBA', (max(1, box[2] + 2 * pad), max(1, box[3] + 2)))
                ImageDraw.Draw(cv).text((pad, 0), value, font=f, fill=(*self.color(a)[:3], 255))
                self.cache[key] = (Sprite(cv), box, f.getmetrics()[0])
                return self.cache[key]
            width = max(1, box[2] - box[0] + 14 * SS)
            height = max(1, box[3] - box[1] + 16 * SS)
            cv = Image.new('RGBA', (width, height))
            d = ImageDraw.Draw(cv)
            d.text((7 * SS - box[0], 8 * SS - box[1]), value, font=f, fill=(*self.color(a)[:3], 255), stroke_width=0)
            cv = cv.resize((width // SS, height // SS), Image.Resampling.LANCZOS)
            self.cache[key] = (Sprite(cv), box, f.getmetrics()[0])
        return self.cache[key]

    def text_origin(self, a):
        """Sprite top-left from the actor's anchor (docs/scene-titles.md, Coordinates)."""
        spr, box, asc = self.text_sprite(a)
        at = a['at']
        if 'sprite' in at:
            return tuple(at['sprite'])
        if 'baseline' in at:
            bx, by = at['baseline']
            if int(a.get('ss', SS)) == 1:
                return (bx - self.TEXT_PAD_1X, by - asc)
            return (bx - (14 - box[0]) / SS, by - (16 - box[1] + asc) / SS)
        raise SceneError(f'{a["id"]}: text needs at.baseline or at.sprite')

    # -- shapes -------------------------------------------------------------------------------
    def color(self, a, key='color'):
        return core.parse_color(a[key], self.sc.palette)

    def shape_sprite(self, a):
        """roundRect / ellipse / ring drawn at 2x; rect is a plain 1x sprite (slim_bar)."""
        t = a['type']
        x0, y0, x1, y1 = a['box']
        if t == 'rect':
            w, h = x1 - x0 + 1, y1 - y0 + 1
            key = ('rect', w, h, self.color(a))
            if key not in self.cache:
                self.cache[key] = Sprite(Image.new('RGBA', (int(w), int(h)), _rgba(self.color(a))))
            return self.cache[key], (x0, y0)
        pad = (2, 3) if t == 'roundRect' else (8, 8)
        w, h = x1 - x0 + pad[0] + pad[1], y1 - y0 + pad[0] + pad[1]
        key = (t, w, h, json.dumps({k: a.get(k) for k in ('color', 'fill', 'stroke', 'strokeColor', 'radius')}))
        if key not in self.cache:
            f = SS
            im = Image.new('RGBA', (int(w) * f, int(h) * f), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            bb = (pad[0] * f, pad[0] * f, (pad[0] + x1 - x0) * f, (pad[0] + y1 - y0) * f)
            self._pil_shape(d, a, bb, f)
            self.cache[key] = Sprite(im.resize((int(w), int(h)), Image.Resampling.LANCZOS))
        return self.cache[key], (x0 - pad[0], y0 - pad[0])

    def _pil_shape(self, d, a, bb, f):
        t = a['type']
        fill = _rgba(core.parse_color(a['fill'], self.sc.palette)) if a.get('fill') is not None else None
        stroke = a.get('stroke', 0)
        sc = _rgba(core.parse_color(a['strokeColor'], self.sc.palette)) if a.get('strokeColor') is not None else None
        if t == 'roundRect':
            d.rounded_rectangle(bb, radius=a.get('radius', 0) * f, fill=fill, outline=sc, width=int(stroke * f) if sc else 1)
        elif t == 'ellipse':
            d.ellipse(bb, fill=fill, outline=sc, width=int(stroke * f) if sc else 1)
        elif t == 'ring':
            d.ellipse(bb, outline=_rgba(self.color(a)), width=int(a.get('stroke', 2) * f))
        elif t == 'line':
            d.line(bb, fill=_rgba(self.color(a), a.get('alpha', 255)), width=int(a.get('width', 1) * f))
        else:
            raise SceneError(f'{a["id"]}: {t} cannot be drawn inside a flattened group')

    def group_sprite(self, g, children):
        f = group_ss(g)  # "ss" (Smart Keycaps, C10) or "supersample" (the Stage13C/14 ports): 3x keys and tags
        key = ('group', g['id'], f, tuple(g['size']),
               json.dumps([{k: v for k, v in c.items() if not k.startswith('_')} for c in children], sort_keys=True, default=str))
        if key not in self.cache:
            gw, gh = int(g['size'][0]), int(g['size'][1])
            im = Image.new('RGBA', (gw * f, gh * f))
            d = ImageDraw.Draw(im)
            for c in children:
                if 'in' in c or 'out' in c:
                    raise SceneError(f'{c["id"]}: children of a flattened group cannot animate on their own')
                if c['type'] == 'text':
                    fo = self.font(c['font'], c['size'], f)
                    al = c.get('align', {})
                    if al.get('h') == 'center' and al.get('v') == 'center':
                        bb = d.textbbox((0, 0), c['text'], font=fo)
                        tx = (gw * f - (bb[2] - bb[0])) / 2 - bb[0]
                        ty = (gh * f - (bb[3] - bb[1])) / 2 - bb[1] + al.get('dy', 0) * f
                        d.text((tx, ty), c['text'], font=fo, fill=_rgba(self.color(c)))
                    elif al.get('h') == 'center' and al.get('v') == 'top':
                        # Ink top at `top` (group px): the Stage13C Mac keys' symbol and name rows.
                        bb = d.textbbox((0, 0), c['text'], font=fo)
                        tx = (gw * f - (bb[2] - bb[0])) / 2 - bb[0]
                        d.text((tx, al['top'] * f - bb[1]), c['text'], font=fo, fill=_rgba(self.color(c)))
                    else:
                        bx, by = c['at']['baseline']
                        d.text((round(bx * f, 6), round(by * f, 6)), c['text'], font=fo, fill=_rgba(self.color(c)), anchor='ls')
                elif c['type'] == 'line':
                    (ax, ay), (bx, by) = c['from'], c['to']
                    self._pil_shape(d, c, (ax * f, ay * f, bx * f, by * f), f)
                else:
                    if 'fillGroup' in c:  # box = the group's size minus insets [left, top, right, bottom]
                        l, t_, r_, b_ = c['fillGroup']
                        x0, y0, x1, y1 = l, t_, gw - r_, gh - b_
                    else:
                        x0, y0, x1, y1 = c['box']
                    self._pil_shape(d, c, (x0 * f, y0 * f, x1 * f, y1 * f), f)
            self.cache[key] = Sprite(im.resize((gw, gh), Image.Resampling.LANCZOS))
        return self.cache[key]

    # -- frame --------------------------------------------------------------------------------
    def _line_points(self, a, progress):
        q = max(0., min(1., progress))
        (ax, ay), (bx, by) = a['from'], a['to']
        return (int(ax), int(ay)), (int(round(ax + (bx - ax) * q)), int(round(ay + (by - ay) * q)))

    def _route_segments(self, a, progress):
        pts = [tuple(int(v) for v in p) for p in a['points']]
        segs = [math.dist(p, q) for p, q in zip(pts, pts[1:])]
        remain = sum(segs) * max(0., min(1., progress))
        out = []
        for p, q, L in zip(pts, pts[1:], segs):
            if remain <= 0:
                break
            end = tuple(round(p[k] + (q[k] - p[k]) * min(1, remain / L)) for k in (0, 1))
            out.append((p, end))
            remain -= L
        return out

    def walk(self, t):
        """Yields (actor, combined channels) in draw order, groups folded into their children."""
        acts = self.sc.actors
        by_id = {a['id']: a for a in acts}
        for a in acts:
            if a.get('_hidden'):
                continue
            ch = core.channels(a, t)
            p = a.get('_parent')
            skip = False
            while p:
                g = by_id[p]
                if g.get('flatten'):
                    skip = True
                    break
                gc = core.channels(g, t)
                for k in ('opacity', 'wipe', 'progress', 'scale'):
                    ch[k] *= gc[k]
                ch['dx'] += gc['dx'] + g.get('at', [0, 0])[0]
                ch['dy'] += gc['dy'] + g.get('at', [0, 0])[1]
                p = g.get('_parent')
            if skip:
                continue
            if a['type'] == 'group' and not a.get('flatten'):
                continue
            yield a, ch

    def _snap(self, v):
        return legacy_round(v)

    def draw_direct(self, canvas, t):
        """Into an opaque RGB frame (the proof's own compositing, bit-exact)."""
        for a, ch in self.walk(t):
            self._draw(a, ch, canvas, None)

    def draw_alpha(self, t):
        acc = np.zeros((self.sc.height, self.sc.width, 4), np.float32)
        for a, ch in self.walk(t):
            self._draw(a, ch, None, acc)
        rgb = np.where(acc[:, :, 3:4] > 0, acc[:, :, :3] / np.maximum(acc[:, :, 3:4], 1e-6), 0)
        out = np.concatenate([rgb, acc[:, :, 3:4]], axis=2)
        return np.uint8(np.clip(np.round(out * 255), 0, 255))

    def _draw(self, a, ch, canvas, acc):
        if ch['scale'] != 1:
            raise SceneError(f'{a["id"]}: scale is not implemented in the sprite2x profile yet')
        if a.get('snap') == 'trunc' or a.get('offsetSnap') == 'trunc':  # Stage13 keycaps: int(dx), int(dy)
            dx, dy = int(ch['dx']), int(ch['dy'])
        else:
            dx, dy = self._snap(ch['dx']), self._snap(ch['dy'])
        t = a['type']
        if t in ('text', 'rect', 'roundRect', 'ellipse', 'ring', 'group'):
            if t == 'text':
                spr = self.text_sprite(a)[0]
                xy = self.text_origin(a)
            elif t == 'group':
                kids = [c for c in self.sc.actors if c.get('_parent') == a['id']]
                spr, xy = self.group_sprite(a, kids), tuple(a['at'])
            else:
                spr, xy = self.shape_sprite(a)
            if canvas is not None:
                spr.draw(canvas, xy, ch['opacity'], dx, dy, ch['wipe'])
            else:
                spr.draw_premul(acc, xy, ch['opacity'], dx, dy, ch['wipe'])
            return
        if t == 'circle':
            self._draw_circle(a, ch, dx, dy, canvas, acc)
            return
        if t in ('line', 'route'):
            op, prog = ch['opacity'], ch['progress']
            if op <= 0 or prog <= 0:
                return
            color = self.color(a)
            segs = [self._line_points(a, prog)] if t == 'line' else self._route_segments(a, prog)
            segs = [((p[0] + dx, p[1] + dy), (q[0] + dx, q[1] + dy)) for p, q in segs]
            if canvas is not None:
                if op < 1 or a.get('opacityMode') == 'mixWith':
                    m = min(1, op)
                    color = tuple(int(round(self.mix_color[i] * (1 - m) + color[i] * m)) for i in range(3))
                for p, q in segs:
                    cv2.line(canvas, p, q, color[:3], int(a.get('width', 1)), cv2.LINE_AA)
            else:
                m = np.zeros(acc.shape[:2], np.uint8)
                for p, q in segs:
                    cv2.line(m, p, q, 255, int(a.get('width', 1)), cv2.LINE_AA)
                al = (m.astype(np.float32) / 255. * min(1, op))[:, :, None]
                src = np.concatenate([np.array(color[:3], np.float32) / 255. * al, al], axis=2)
                acc[:] = src + acc * (1 - al)
            return
        raise SceneError(f'{a["id"]}: {t} is not drawn by the sprite2x profile')

    def _draw_circle(self, a, ch, dx, dy, canvas, acc):
        """cv2.circle(..., LINE_AA): "fill": true is a disc (thickness -1), else a ring of "width" px.
        Opacity on an opaque frame mixes the colour with mixColor, like a line ("mix": "trunc" truncates
        the mixed channels instead of rounding: the Stage11 dot did)."""
        op = ch['opacity']
        if op <= 0:
            return
        cx, cy = int(a['center'][0]) + dx, int(a['center'][1]) + dy
        r = int(a['radius'])
        thick = -1 if a.get('fill', True) else int(a.get('width', 1))
        color = self.color(a)
        if canvas is not None:
            if op < 1 or a.get('opacityMode') == 'mixWith':
                m = min(1, op)
                mixed = [self.mix_color[i] * (1 - m) + color[i] * m for i in range(3)]
                color = tuple(int(v) if a.get('mix') == 'trunc' else int(round(v)) for v in mixed)
            cv2.circle(canvas, (cx, cy), r, color[:3], thick, cv2.LINE_AA)
        else:
            m = np.zeros(acc.shape[:2], np.uint8)
            cv2.circle(m, (cx, cy), r, 255, thick, cv2.LINE_AA)
            al = (m.astype(np.float32) / 255. * min(1, op))[:, :, None]
            src = np.concatenate([np.array(color[:3], np.float32) / 255. * al, al], axis=2)
            acc[:] = src + acc * (1 - al)

    # -- geometry for compare.py --------------------------------------------------------------
    def rest_boxes(self, t):
        by_id = {a['id']: a for a in self.sc.actors}
        boxes = {}
        for a, ch in self.walk(t):
            # Actors inside plain groups are in group coordinates: add the groups' "at".
            ox = oy = 0
            p = a.get('_parent')
            while p:
                g = by_id[p]
                ox += g.get('at', [0, 0])[0]; oy += g.get('at', [0, 0])[1]
                p = g.get('_parent')
            tp = a['type']
            if tp == 'text':
                spr = self.text_sprite(a)[0]; x, y = self.text_origin(a)
                b = (x, y, x + spr.w, y + spr.h)
            elif tp in ('line', 'route'):
                pts = [a['from'], a['to']] if tp == 'line' else a['points']
                w = a.get('width', 1) + 2
                xs, ys = [p[0] for p in pts], [p[1] for p in pts]
                b = (min(xs) - w, min(ys) - w, max(xs) + w + 1, max(ys) + w + 1)
            elif tp == 'group':
                gx, gy = a['at']; b = (gx, gy, gx + a['size'][0], gy + a['size'][1])
            elif tp == 'circle':
                (cx, cy), r = a['center'], a['radius'] + 2
                b = (cx - r, cy - r, cx + r + 1, cy + r + 1)
            else:
                spr, (x, y) = self.shape_sprite(a)
                b = (x, y, x + spr.w, y + spr.h)
            boxes[a['id']] = (b[0] + ox, b[1] + oy, b[2] + ox, b[3] + oy)
        return boxes


# ----------------------------------------------------------------------------------------------
# mask1x profile: Stage03b maths. Full-size 8-bit text masks drawn 1x with RAQM ('lt' anchor),
# shifted with a bicubic affine, clipped by rectangles, composited with alpha_composite on an
# RGBA canvas; rectangles are written straight into the canvas (later shapes replace earlier).

class Mask1x:
    def __init__(self, sc, font_dirs=()):
        self.sc, self.font_dirs = sc, font_dirs
        self.by_id = {a['id']: a for a in sc.actors}
        self._widths = {}
        self._mask_cache = {}

    def font(self, key, size):
        return _truetype(font_path(self.sc, key, self.font_dirs), max(10, round(size)), True)

    def color(self, a, key='color'):
        return core.parse_color(a[key], self.sc.palette)

    def text_xy(self, a):
        at = a['at']
        if 'lt' in at:
            return tuple(at['lt'])
        if 'baseline' in at:
            f = self.font(a['font'], a['size'])
            k = f.getbbox(a['text'], anchor='lt')[1] - f.getbbox(a['text'], anchor='ls')[1]
            bx, by = at['baseline']
            return (bx, by - k)
        raise SceneError(f'{a["id"]}: text needs at.baseline or at.lt')

    def text_mask(self, a):
        W, H = self.sc.width, self.sc.height
        f = self.font(a['font'], a['size'])
        m = Image.new('L', (W, H)); d = ImageDraw.Draw(m)
        xy = self.text_xy(a)
        sp = a.get('letterSpacing', 0)
        if not sp:
            d.text(xy, a['text'], font=f, fill=255, anchor='lt', stroke_width=0)
        else:
            # One character at a time, as the proofs did: the pen moves by the character's advance
            # (textlength, already on hb-ft's 26.6 grid) plus the spacing, in float, and each
            # character is drawn on the pixel PIL would snap that pen to (pil_pen_px: the same
            # pixels as drawing at the fractional x). ScenePainter's spacedLayout mirrors this.
            x, y = xy
            for c in a['text']:
                d.text((pil_pen_px(x), y), c, font=f, fill=255, anchor='lt'); x += d.textlength(c, font=f) + sp
        return m

    def mask(self, a):
        key = (a['id'], a['text'], a['font'], a['size'], json.dumps(a['at']))
        if key not in self._mask_cache:
            self._mask_cache[key] = self.text_mask(a)
        return self._mask_cache[key]

    def rest_width(self, a):
        """Width of a rect at rest: its box, or fitTo another actor's ink plus padding."""
        if a['id'] in self._widths:
            return self._widths[a['id']]
        x0, y0, x1, y1 = a['box']
        w = x1 - x0
        fit = a.get('fitTo')
        if fit:
            tgt = self.by_id[fit['actor']]
            ink_right = self.mask(tgt).getbbox()[2]
            w = max(fit.get('min', 0), ink_right - x0 + fit.get('pad', 0))
            if 'max' in fit:  # Stage03b A: min(w-55, max(155, nb[2]+8))
                w = min(fit['max'], w)
        if 'widthOf' in a:
            w = min(self.rest_width(self.by_id[i]) for i in a['widthOf'])
        self._widths[a['id']] = w
        return w

    def current_box(self, a, ch, origin=(0, 0)):
        """The box as it is now. `origin` makes it relative to a layer (see the rect draw)."""
        ox, oy = origin
        x0, y0, x1, y1 = a['box']
        x0, y0, x1, y1 = x0 - ox, y0 - oy, x1 - ox, y1 - oy
        if a.get('wipeDir') == 'down':  # Stage03b C stem: the height grows
            return (x0, y0, x0 + self.rest_width(a), y0 + (y1 - y0) * ch['wipe'])
        return (x0, y0, x0 + self.rest_width(a) * ch['wipe'], y1)

    def draw(self, t):
        W, H = self.sc.width, self.sc.height
        c = Image.new('RGBA', (W, H), (0, 0, 0, 0))
        for a in self.sc.actors:
            ch = core.channels(a, t)
            tp = a['type']
            if tp in ('rect', 'roundRect'):
                d = ImageDraw.Draw(c, 'RGBA')
                col = self.color(a)
                A = col[3] if len(col) == 4 else 255
                # The scripts built and truncated the box in their overlay layer's own coordinates;
                # doing it in absolute ones can land a float hair across a whole pixel (Stage03b C
                # frame 15: 18 + 166·a = 100.99999 in the layer, 846.0 on the canvas).
                ox, oy = (self.sc.raw.get('preview', {}).get('legacy', {}).get('overlayRect') or [0, 0])[:2]
                b = tuple(int(v) + o for v, o in zip(self.current_box(a, ch, (ox, oy)), (ox, oy, ox, oy)))
                d.rounded_rectangle(b, radius=a.get('radius', 0), fill=(*col[:3], round(A * ch['opacity'])))
            elif tp == 'text':
                alpha = ch['opacity']
                if alpha <= 0:
                    continue
                m = self.mask(a)
                m = m.transform(m.size, Image.Transform.AFFINE, (1, 0, -ch['dx'], 0, 1, -ch['dy']), resample=Image.Resampling.BICUBIC, fillcolor=0)
                clip = a.get('clipTo')
                if clip:
                    tgt = self.by_id[clip['actor']]
                    bx0, by0, bx1, by1 = self.current_box(tgt, core.channels(tgt, t))
                    l, tp_, r, bt = clip.get('inset', [0, 0, 0, 0])
                    cm = Image.new('L', m.size)
                    cx0, cy0, cx1, cy1 = bx0 + l, by0 + tp_, bx1 - r, by1 - bt
                    if cx1 >= cx0 and cy1 >= cy0:  # an empty clip hides the text
                        ImageDraw.Draw(cm).rectangle((cx0, cy0, cx1, cy1), fill=255)
                    m = Image.composite(m, Image.new('L', m.size), cm)
                cr = a.get('clipRect')
                if cr:  # a fixed window whose top rises with the entrance (Stage03b A/C)
                    blk = a.get('in')
                    p = core.phase(t, float(blk['start']), float(blk.get('dur', 0)), blk.get('ease')) if blk else 1.0
                    rise = (1 - p) * cr.get('rise', 0)
                    x0, y0, x1, y1 = cr['box']
                    y0 = y0 + (round(rise) if cr.get('riseSnap') == 'round' else int(rise))
                    cm = Image.new('L', m.size)
                    if y1 >= y0 and x1 >= x0:
                        ImageDraw.Draw(cm).rectangle((x0, y0, x1, y1), fill=255)
                    m = Image.composite(m, Image.new('L', m.size), cm)
                if alpha < 1:
                    m = m.point(lambda p: round(p * alpha))
                layer = Image.new('RGBA', m.size, (*self.color(a)[:3], 0)); layer.putalpha(m)
                c.alpha_composite(layer)
            else:
                raise SceneError(f'{a["id"]}: {tp} is not drawn by the mask1x profile yet')
        return c

    def rest_boxes(self, t):
        boxes = {}
        for a in self.sc.actors:
            if a['type'] == 'text':
                bb = self.mask(a).getbbox()
                if bb:
                    boxes[a['id']] = bb
            else:
                x0, y0, x1, y1 = self.current_box(a, core.channels(a, t))
                boxes[a['id']] = (int(x0), int(y0), int(x1) + 1, int(y1) + 1)
        return boxes


def make_renderer(sc, font_dirs=()):
    return (Sprite2x if sc.profile == 'sprite2x' else Mask1x)(sc, font_dirs)


# ----------------------------------------------------------------------------------------------
# Frames and outputs

class Job:
    def __init__(self, sc, font_dirs=(), fps=None, duration=None, assets=()):
        self.sc = sc
        self.r = make_renderer(sc, font_dirs)
        self.fps = float(fps or sc.design_fps)
        self.duration = float(duration or sc.design_duration)
        self.tmap = core.time_map(sc, self.duration)
        self.assets = [Path(p) for p in assets]
        self.count = int(round(self.duration * self.fps))

    def design_t(self, i):
        t = i / self.fps
        return self.tmap(core.cadence_time(self.sc, t, self.fps))

    def alpha_frame(self, i) -> np.ndarray:
        t = self.design_t(i)
        if isinstance(self.r, Sprite2x):
            return self.r.draw_alpha(t)
        return np.array(self.r.draw(t))

    def direct_frame(self, i) -> np.ndarray:
        """sprite2x over BASE, drawn as the proof drew it."""
        bg = matte_for(self.sc, self.r.mix_color)
        self.r.draw_direct(bg, self.design_t(i))
        return bg

    def find_asset(self, name):
        for d in [*self.assets, *(([self.sc.path.parent]) if self.sc.path else [])]:
            p = d / name
            if p.exists():
                return p
        raise SceneError(f'preview asset {name} not found; pass --assets <folder>')

    def preview_mp4(self, dst: Path):
        pv = self.sc.raw.get('preview', {})
        bg = pv.get('background', {'kind': 'base'})
        enc = pv.get('encode', {})
        x264 = ['-c:v', 'libx264', '-preset', enc.get('preset', 'veryfast'), '-crf', str(enc.get('crf', 18)),
                '-pix_fmt', 'yuv420p']
        W, H, fps = self.sc.width, self.sc.height, self.fps
        fr = str(int(fps)) if float(fps).is_integer() else str(fps)
        if bg.get('kind') in ('base', 'solid') and isinstance(self.r, Sprite2x):
            cmd = ['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24',
                   '-s', f'{W}x{H}', '-r', fr, '-i', '-', '-an', *x264, '-movflags', '+faststart', str(dst)]
            p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stderr=subprocess.PIPE)
            try:
                for i in range(self.count):
                    p.stdin.write(self.direct_frame(i).tobytes())
            finally:
                p.stdin.close()
            err = p.stderr.read().decode('utf-8', 'replace')
            if p.wait():
                raise RuntimeError(err[-1500:])
            return dst
        # Everything else: the alpha frames laid over the background by ffmpeg's overlay filter,
        # which is how the Stage03b proofs were composited.
        tmp = Path(tempfile.mkdtemp(prefix='scene-ref-'))
        try:
            rect = pv.get('legacy', {}).get('overlayRect')  # [x, y, w, h] of the proof's layer
            for i in range(self.count):
                im = Image.fromarray(self.alpha_frame(i), 'RGBA')
                if rect:
                    x, y, w, h = rect
                    im = im.crop((x, y, x + w, y + h))
                im.save(tmp / f'{i:04d}.png', compress_level=2)
            ox, oy = (rect[0], rect[1]) if rect else (0, 0)
            inputs, chain = [], ''
            if bg.get('kind') == 'video':
                inputs += ['-i', str(self.find_asset(bg['file']))]
            else:
                Image.fromarray(matte_for(self.sc, (9, 12, 17))).save(tmp / 'base.png')
                inputs += ['-loop', '1', '-framerate', fr, '-i', str(tmp / 'base.png')]
            n = 1
            last = '[0:v]'
            for ov in bg.get('overlays', []):
                inputs += ['-loop', '1', '-framerate', fr, '-i', str(self.find_asset(ov))]
                chain += f'{last}[{n}:v]overlay=0:0:shortest=1[b{n}];'
                last = f'[b{n}]'; n += 1
            inputs += ['-framerate', fr, '-i', str(tmp / '%04d.png')]
            chain += f'{last}[{n}:v]overlay={ox}:{oy}:shortest=1,format=yuv420p[v]'
            cmd = ['ffmpeg', '-y', '-v', 'error', *inputs, '-filter_complex', chain, '-map', '[v]',
                   '-frames:v', str(self.count), '-r', fr, *x264, '-an', '-movflags', '+faststart', str(dst)]
            subprocess.run(cmd, check=True)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        return dst


def parse_params(items):
    out = {}
    for it in items or []:
        k, _, v = it.partition('=')
        try:
            out[k] = json.loads(v)
        except json.JSONDecodeError:
            out[k] = v
    return out


def cmd_render(o):
    sc = core.load_scene(o.scene, parse_params(o.param))
    job = Job(sc, o.font_dir, o.fps, o.duration, o.assets)
    out = Path(o.out); out.mkdir(parents=True, exist_ok=True)
    frames = range(job.count) if not o.frames else [int(x) for x in o.frames.split(',')]
    if not o.no_png:
        (out / 'alpha').mkdir(exist_ok=True)
        for i in frames:
            Image.fromarray(job.alpha_frame(i), 'RGBA').save(out / 'alpha' / f'{i:04d}.png', compress_level=2)
    if not o.no_mp4:
        dst = job.preview_mp4(out / f'{sc.raw["id"]}.mp4')
        print(dst)
    print(json.dumps({'scene': sc.raw['id'], 'frames': job.count, 'fps': job.fps, 'params': sc.params}))


def cmd_anchor(o):
    """Converts a script's draw position into the scene's baseline anchor (and prints both)."""
    if o.profile == 'sprite2x':
        f = _truetype(o.font, o.size * SS, False)
        box = f.getbbox(o.text); asc = f.getmetrics()[0]
        bx, by = o.at[0] + (14 - box[0]) / SS, o.at[1] + (16 - box[1] + asc) / SS
    else:
        f = _truetype(o.font, max(10, round(o.size)), True)
        k = f.getbbox(o.text, anchor='lt')[1] - f.getbbox(o.text, anchor='ls')[1]
        bx, by = o.at[0], o.at[1] + k
    print(json.dumps({'baseline': [bx, by]}))


def cmd_validate(o):
    sc = core.load_scene(o.scene, parse_params(o.param))
    hs, he = core.scene_events(sc)
    r = make_renderer(sc, o.font_dir)
    a = Job(sc, o.font_dir)
    i0, i1 = math.ceil(hs * a.fps) + 1, math.floor(he * a.fps) - 1
    still = i1 <= i0 or np.array_equal(a.alpha_frame(i0), a.alpha_frame(i1))
    print(json.dumps({'ok': bool(still), 'actors': len(sc.actors), 'hold': [hs, he], 'holdIsStatic': bool(still),
                      'profile': sc.profile, 'params': sc.params}, indent=1))
    return 0 if still else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    r = sub.add_parser('render'); r.add_argument('scene'); r.add_argument('--out', required=True)
    r.add_argument('--frames'); r.add_argument('--no-mp4', action='store_true'); r.add_argument('--no-png', action='store_true')
    r.add_argument('--fps', type=float); r.add_argument('--duration', type=float)
    for p in (r, sub.add_parser('validate')):
        if p is not r:
            p.add_argument('scene')
        p.add_argument('--param', action='append', help='name=value (JSON value or text)')
        p.add_argument('--font-dir', action='append', default=[])
    r.add_argument('--assets', action='append', default=[], help='folder with the preview background files')
    an = sub.add_parser('anchor'); an.add_argument('--profile', choices=sorted(core.PROFILES), required=True)
    an.add_argument('--font', required=True); an.add_argument('--size', type=int, required=True)
    an.add_argument('--text', required=True); an.add_argument('--at', type=float, nargs=2, required=True)
    o = ap.parse_args(argv)
    try:
        return {'render': cmd_render, 'anchor': cmd_anchor, 'validate': cmd_validate}[o.cmd](o) or 0
    except SceneError as e:
        print(f'scene error: {e}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())
