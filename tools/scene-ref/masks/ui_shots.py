#!/usr/bin/env python3
"""Draws the mask UI screenshots of docs/screenshots/scene-mask-ui/ (docs/scene-mask-ui.md).

  python3 -I tools/scene-ref/masks/ui_shots.py MASKUI_CLI [OUT_DIR]

MASKUI_CLI is the binary built from tests/tools/maskui_cli.cpp (core only). Every panel row, sentence,
outline and handle in the pictures is what the core answers for the scripted edits (the same code the MCP
tools run); the picture of the title is the Python reference's own render of the edited scene. The widgets
are DRAWN HERE with PIL to the layout of src/qml/components/scenemask/*.qml: they are NOT screenshots of the
QML engine, which could not be run where this was written.
"""
import copy
import json
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import render  # noqa: E402
import scene_core as core  # noqa: E402

CLI = sys.argv[1]
OUT = Path(sys.argv[2]) if len(sys.argv) > 2 else HERE.parents[2] / 'docs' / 'screenshots' / 'scene-mask-ui'
OUT.mkdir(parents=True, exist_ok=True)

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
BOLD = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
F = {n: ImageFont.truetype(FONT, n) for n in (11, 12, 13, 15)}
FB = ImageFont.truetype(BOLD, 13)
BG, PANEL, PANEL2, BORDER = (24, 26, 31), (33, 36, 43), (46, 50, 59), (68, 73, 84)
TEXT, DIM, ACCENT, RED = (226, 229, 235), (150, 156, 168), (86, 156, 255), (240, 98, 98)
W, H = 1280, 720
PIC = (24, 56, 24 + 800, 56 + 450)  # where the title is drawn, 800 x 450 (the canvas is 1920 x 1080)
K = 800 / 1920


def scene(name):
    return json.loads((HERE / 'scenes' / f'{name}.scene.json').read_text(encoding='utf-8'))


def run_cli(doc, steps, actor, mask='', t=0.0):
    with tempfile.NamedTemporaryFile('w', suffix='.json', delete=False) as f:
        json.dump({'doc': doc, 'steps': steps, 'actor': actor, 'mask': mask, 't': t}, f)
    out = subprocess.run([CLI, f.name], capture_output=True, check=True, text=True).stdout
    Path(f.name).unlink()
    return json.loads(out)


def picture(doc, t):
    job = render.Job(core.load_scene(copy.deepcopy(doc)))
    i = int(round(t * job.fps))
    a = job.alpha_frame(i).astype(np.float64) / 255.0
    base = np.zeros(a.shape[:2] + (3,)) + np.array([22, 30, 40])
    base[::40, :, :] += 6
    base[:, ::40, :] += 6
    rgb = a[:, :, :3] * a[:, :, 3:4] if False else a[:, :, :3] * a[:, :, 3:4]
    out = rgb * 255 + base * (1 - a[:, :, 3:4])
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).resize((800, 450), Image.LANCZOS)


class Shot:
    def __init__(self, title):
        self.im = Image.new('RGB', (W, H), BG)
        self.d = ImageDraw.Draw(self.im)
        self.d.text((24, 22), title, font=FB, fill=TEXT)
        self.y = 56
        self.px = 856  # the panel column

    # ---- preview ----
    def put_picture(self, pic):
        self.im.paste(pic, PIC[:2])
        self.d.rectangle(PIC, outline=BORDER)

    def pt(self, p):
        return (PIC[0] + p[0] * K, PIC[1] + p[1] * K)

    def poly(self, pts, fill=None, width=2, dotted=False):
        if not pts:
            return
        q = [self.pt(p) for p in pts]
        q.append(q[0])
        if not dotted:
            self.d.line(q, fill=fill, width=width)
            return
        for a, b in zip(q, q[1:]):  # dots every 5 px
            n = max(1, int(np.hypot(b[0] - a[0], b[1] - a[1]) / 5))
            for k in range(n):
                x = a[0] + (b[0] - a[0]) * k / n
                y = a[1] + (b[1] - a[1]) * k / n
                self.d.ellipse((x - 1.2, y - 1.2, x + 1.2, y + 1.2), fill=fill)

    def gizmo(self, g, points=False):
        self.poly(g['edge'], (255, 255, 255), 1)
        self.poly(g['outline'], ACCENT, 2)
        self.poly(g['featherOutline'], ACCENT, 2, dotted=True)
        for h in g['handles']:
            x, y = self.pt((h['x'], h['y']))
            if h['kind'] == 'point' and points:
                self.d.rectangle((x - 6, y - 6, x + 6, y + 6), fill=(255, 255, 255), outline=ACCENT, width=2)
            elif h['kind'] == 'feather':
                self.d.ellipse((x - 7, y - 7, x + 7, y + 7), fill=PANEL, outline=ACCENT, width=2)
            elif h['kind'] == 'corner':
                self.d.rectangle((x - 5, y - 5, x + 5, y + 5), fill=(255, 255, 255), outline=ACCENT, width=2)

    def toolbar(self, active):
        x0, y0 = PIC[0] + 10, PIC[1] + 10
        self.d.rounded_rectangle((x0, y0, x0 + 330, y0 + 36), 6, fill=PANEL, outline=BORDER)
        names = ['Select', 'Reframe', 'Camera', '|', 'Rect', 'Ellipse', 'Pen', 'Edit']
        x = x0 + 8
        for n in names:
            if n == '|':
                self.d.line((x + 2, y0 + 8, x + 2, y0 + 28), fill=BORDER)
                x += 10
                continue
            on = n == active
            self.d.rounded_rectangle((x, y0 + 5, x + 36, y0 + 31), 4, fill=ACCENT if on else PANEL2)
            self.d.text((x + 18, y0 + 18), n[:3], font=F[11], fill=(255, 255, 255) if on else DIM, anchor='mm')
            x += 40

    # ---- panel ----
    def panel_begin(self):
        self.d.rounded_rectangle((self.px - 12, 40, W - 20, H - 24), 8, fill=PANEL, outline=BORDER)
        self.y = 56

    def label(self, text, dim=False, bold=False, color=None, wrap=44):
        for line in _wrap(text, wrap):
            self.d.text((self.px, self.y), line, font=FB if bold else F[12], fill=color or (DIM if dim else TEXT))
            self.y += 17
        self.y += 3

    def button(self, x, text, w=None, on=False, dim=False):
        w = w or int(self.d.textlength(text, font=F[12])) + 20
        self.d.rounded_rectangle((x, self.y, x + w, self.y + 26), 5, fill=ACCENT if on else PANEL2, outline=BORDER)
        self.d.text((x + w / 2, self.y + 13), text, font=F[12], fill=(255, 255, 255) if on else (DIM if dim else TEXT), anchor='mm')
        return x + w + 6

    def buttons(self, items, on=None):
        x = self.px
        for it in items:
            x = self.button(x, it, on=(it == on))
        self.y += 34

    def row(self, r, selected, locked_hint=True):
        w = W - 20 - self.px - 12
        self.d.rounded_rectangle((self.px - 6, self.y, self.px + w, self.y + 30), 5, fill=PANEL2 if selected else PANEL)
        eye = 'o' if r['enabled'] else '-'
        self.d.text((self.px + 6, self.y + 15), eye, font=FB, fill=TEXT if r['enabled'] else DIM, anchor='lm')
        self.d.text((self.px + 28, self.y + 15), r['label'], font=F[12], fill=TEXT, anchor='lm')
        mode = r['mode'].capitalize()
        self.d.rounded_rectangle((self.px + 150, self.y + 4, self.px + 250, self.y + 26), 4, fill=PANEL, outline=BORDER)
        self.d.text((self.px + 158, self.y + 15), mode + (' (first)' if r['modeLocked'] else ''), font=F[11],
                    fill=DIM if r['modeLocked'] else TEXT, anchor='lm')
        inv = r['invert']
        self.d.rounded_rectangle((self.px + 258, self.y + 4, self.px + 284, self.y + 26), 4, fill=ACCENT if inv else PANEL, outline=BORDER)
        self.d.text((self.px + 271, self.y + 15), 'inv', font=F[11], fill=(255, 255, 255) if inv else DIM, anchor='mm')
        self.d.text((self.px + 296, self.y + 15), 'dup  del', font=F[11], fill=DIM, anchor='lm')
        self.y += 33

    def detail(self, r):
        self.label(r['summary'], wrap=46)
        for w in r['warnings']:
            self.label('! ' + w, color=(240, 190, 90))
        self.label('Soft edge')
        self.buttons(['Hard', 'Soft', 'Very soft'], on=('Hard' if r['feather'] == 0 else 'Soft' if abs(r['feather'] - 20) < .5
                                                         else 'Very soft' if abs(r['feather'] - 60) < .5 else None))
        self.field('Soft edge (px)', r['feather'])
        self.d.text((self.px, self.y), 'More  (grow or shrink, rotate, strength, resets)', font=F[11], fill=ACCENT)
        self.y += 24

    def field(self, name, value):
        self.d.text((self.px, self.y), name, font=F[11], fill=DIM)
        self.y += 15
        self.d.rounded_rectangle((self.px, self.y, self.px + 150, self.y + 24), 4, fill=PANEL2, outline=BORDER)
        self.d.text((self.px + 8, self.y + 12), f'{value:g}', font=F[12], fill=TEXT, anchor='lm')
        self.y += 32

    def matte(self, m, shot_rows=None):
        self.label('Matte', bold=True)
        self.label(m['summary'], wrap=46)
        self.y += 2
        x = self.button(self.px, 'Use layer above as matte', dim=not m['above'], on=False)
        self.y += 34
        self.d.rounded_rectangle((self.px, self.y, self.px + 280, self.y + 26), 4, fill=PANEL2, outline=BORDER)
        self.d.text((self.px + 8, self.y + 13), m.get('sourceLabel', 'None'), font=F[12], fill=TEXT, anchor='lm')
        self.y += 36
        if m.get('sourceBox'):
            bx, by, bw, bh = m['sourceBox']
            self.d.rectangle((self.px, self.y, self.px + 120, self.y + 68), fill=PANEL2, outline=BORDER)
            k = 120 / 1920
            self.d.rectangle((self.px + bx * k, self.y + by * k, self.px + (bx + bw) * k, self.y + (by + bh) * k),
                             fill=(200, 200, 200), outline=ACCENT)
            self.d.text((self.px + 132, self.y + 6), 'where the matte layer is', font=F[11], fill=DIM)
            self.y += 76
            self.buttons(['Where it is drawn', 'Where it is bright'], on='Where it is bright' if m['mode'] == 'luma' else 'Where it is drawn')
            self.d.text((self.px, self.y), ('[x] ' if m['invert'] else '[ ] ') + 'Invert the matte', font=F[12], fill=TEXT)
            self.y += 22
        for w in m.get('warnings', []):
            self.label('! ' + w, color=(240, 190, 90))

    def error(self, text):
        self.label(text, color=RED, wrap=46)

    def save(self, name):
        self.im.save(OUT / name)
        print(name)


def _wrap(text, n):
    out, line = [], ''
    for w in text.split():
        if len(line) + len(w) + 1 > n:
            out.append(line)
            line = w
        else:
            line = (line + ' ' + w).strip()
    return out + [line] if line else out


def strip_masks(doc):
    d = copy.deepcopy(doc)
    for a in d['actors']:
        a.pop('masks', None)
        a.pop('matte', None)
    return d


def main():
    base = strip_masks(scene('01_iris_feather'))

    # 1: nothing yet
    r = run_cli(base, [], 'plate', t=1.0)
    s = Shot('1  A layer with no masks: the empty state says what to do')
    s.put_picture(picture(base, 1.0)); s.toolbar('Ellipse')
    s.d.text((PIC[0] + 12, PIC[3] - 24), 'Drag to draw. Hold Alt to draw from the centre, Shift to keep it square.', font=F[12], fill=TEXT)
    s.panel_begin(); s.label('Masks and mattes', bold=True)
    s.label('Layer'); s.d.rounded_rectangle((s.px, s.y, s.px + 280, s.y + 26), 4, fill=PANEL2, outline=BORDER)
    s.d.text((s.px + 8, s.y + 13), 'plate', font=F[12], fill=TEXT, anchor='lm'); s.y += 36
    s.buttons(['Rect', 'Ellipse', 'Pen', 'Edit', '+ Add'], on='Ellipse')
    s.label('No masks yet. A mask shows only part of a layer. Pick a shape above and draw on the picture, or start from one of these.', wrap=46)
    s.buttons(['Box', 'Oval', 'Free shape'])
    s.matte(r['matte'])
    s.save('01-empty-state.png')

    # 2: an ellipse with a soft edge, the dotted feather outline and its handle
    steps = [{'tool': 'add_scene_mask', 'args': {'actor': 'plate', 'shape': 'ellipse', 'drag': [560, 270, 1360, 810], 'feather': 60}}]
    r = run_cli(base, steps, 'plate', 'mask1', 1.0)
    s = Shot('2  Ellipse mask: the dotted line is how far the soft edge reaches, the round handle drags it')
    s.put_picture(picture(r['doc'], 1.0)); s.toolbar('Edit'); s.gizmo(r['gizmo'])
    s.panel_begin(); s.label('Masks and mattes', bold=True)
    for i, row in enumerate(r['rows']):
        s.row(row, i == 0)
    s.detail(r['rows'][0])
    s.save('02-ellipse-feather-dotted-outline.png')

    # 3: combine modes (the reference's own golden scene)
    g2 = scene('02_combine_modes')
    r = run_cli(g2, [], 'plate', 'b', 1.0)
    s = Shot('3  Four masks on one layer: add, subtract, intersect, add (the first is always add)')
    s.put_picture(picture(g2, 1.0)); s.toolbar('Edit'); s.gizmo(r['gizmo'])
    s.panel_begin(); s.label('Masks and mattes', bold=True)
    for i, row in enumerate(r['rows']):
        s.row(row, row['id'] == 'b')
    s.detail(next(x for x in r['rows'] if x['id'] == 'b'))
    s.save('03-combine-modes.png')

    # 4: a freehand path, its points, one dragged
    stroke = [[960 + 330 * np.cos(a) * (1 + .25 * np.sin(5 * a)), 540 + 220 * np.sin(a) * (1 + .25 * np.sin(5 * a))] for a in np.linspace(0, 2 * np.pi, 400)]
    steps = [{'tool': 'add_scene_mask', 'args': {'actor': 'plate', 'shape': 'path', 'stroke': stroke, 'feather': 14}},
             {'tool': 'edit_scene_mask_point', 'args': {'actor': 'plate', 'mask': 'mask1', 'op': 'move', 'index': 3, 'x': 1180, 'y': 250}}]
    r = run_cli(base, steps, 'plate', 'mask1', 1.0)
    s = Shot('4  Free shape: drag a point (it is one undo step), double-click an edge to add one')
    s.put_picture(picture(r['doc'], 1.0)); s.toolbar('Edit'); s.gizmo(r['gizmo'], points=True)
    s.panel_begin(); s.label('Masks and mattes', bold=True)
    for i, row in enumerate(r['rows']):
        s.row(row, True)
    s.detail(r['rows'][0])
    s.label('%d points after simplifying a stroke of %d samples.' % (len(r['rows'][0]['points']), len(stroke)), dim=True)
    s.save('04-free-shape-points.png')

    # 5: animated mask (a key) and "Recording"
    steps = [{'tool': 'add_scene_mask', 'args': {'actor': 'plate', 'shape': 'ellipse', 'drag': [860, 440, 1060, 640]}},
             {'tool': 'set_scene_mask', 'args': {'actor': 'plate', 'mask': 'mask1', 'property': 'radii', 'value': [560, 380], 't': 1.2, 'key': True}},
             {'tool': 'set_scene_mask', 'args': {'actor': 'plate', 'mask': 'mask1', 'property': 'feather', 'value': 80, 't': 1.2, 'key': True}}]
    r = run_cli(base, steps, 'plate', 'mask1', 0.6)
    s = Shot('5  An iris that opens: a change made at another time makes keyframes (the toolbar says Recording)')
    s.put_picture(picture(r['doc'], 0.6)); s.toolbar('Edit'); s.gizmo(r['gizmo'])
    s.d.ellipse((PIC[0] + 350, PIC[1] + 22, PIC[0] + 360, PIC[1] + 32), fill=RED)
    s.d.text((PIC[0] + 366, PIC[1] + 27), 'Recording', font=F[12], fill=RED, anchor='lm')
    s.panel_begin(); s.label('Masks and mattes', bold=True)
    s.row(r['rows'][0], True); s.detail(r['rows'][0])
    s.label('Animated: ' + ', '.join(r['rows'][0]['keyed']) + '. A change at another time adds a keyframe.', dim=True)
    s.save('05-animated-iris-recording.png')

    # 6: a matte from the layer above
    mdoc = base
    steps = [{'tool': 'set_scene_matte', 'args': {'actor': 'plate', 'source': 'above'}}]
    r = run_cli(mdoc, steps, 'plate', '', 1.0)
    s = Shot('6  "Use layer above as matte": the plate shows only where the title is drawn, and the title itself is hidden')
    s.put_picture(picture(r['doc'], 1.0)); s.toolbar('Select')
    s.panel_begin(); s.label('Masks and mattes', bold=True)
    s.label('No masks on this layer.', dim=True)
    s.matte(r['matte'] | {'sourceBox': [330, 380, 1260, 160]})
    s.save('06-matte-layer-above.png')

    # 7: refusals in words
    steps = [{'tool': 'add_scene_mask', 'args': {'actor': 'plate', 'shape': 'rect', 'mode': 'subtract'}},
             {'tool': 'set_scene_matte', 'args': {'actor': 'title', 'source': 'plate'}},
             {'tool': 'set_scene_matte', 'args': {'actor': 'plate', 'source': 'title'}},
             {'tool': 'add_scene_mask', 'args': {'actor': 'plate', 'shape': 'path', 'stroke': [[1, 1], [2, 2]]}}]
    r = run_cli(base, steps, 'plate', '', 1.0)
    s = Shot('7  What it will not do, said in words (the same sentences an MCP caller gets)')
    s.put_picture(picture(base, 1.0)); s.toolbar('Select')
    s.panel_begin(); s.label('Masks and mattes', bold=True)
    for e in r['errors']:
        s.label(e['tool'], dim=True)
        s.error(e['error'])
        s.y += 6
    s.save('07-refusals-in-words.png')


if __name__ == '__main__':
    main()
