#!/usr/bin/env python3
"""Draws the motion expression UI pictures of docs/screenshots/scene-fx-ui/ (docs/scene-fx-ui.md).

  python3 -I tools/scene-ref/fx/ui_shots.py FXUI_CLI [OUT_DIR]

FXUI_CLI is the binary built from tests/tools/fxui_cli.cpp (core only). Every menu entry, reason, sentence, slider
range, default and tooltip in the pictures is what the core answers for the scripted edits (the same code the MCP
tools run); the picture of the title is the Python reference's own render of the edited scene. The widgets are
DRAWN HERE with PIL to the layout of src/qml/components/scenefx/*.qml: they are NOT screenshots of the QML
engine, which could not be run where this was written.
"""
import copy
import json
import subprocess
import sys
import tempfile
import textwrap
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import render  # noqa: E402
import scene_core as core  # noqa: E402

CLI = sys.argv[1]
OUT = Path(sys.argv[2]) if len(sys.argv) > 2 else HERE.parents[2] / 'docs' / 'screenshots' / 'scene-fx-ui'
OUT.mkdir(parents=True, exist_ok=True)

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
BOLD = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
F = {n: ImageFont.truetype(FONT, n) for n in (11, 12, 13, 15)}
FB = ImageFont.truetype(BOLD, 13)
BG, PANEL, PANEL2, BORDER = (24, 26, 31), (33, 36, 43), (46, 50, 59), (68, 73, 84)
TEXT, DIM, ACCENT, RED, OFF = (226, 229, 235), (150, 156, 168), (86, 156, 255), (240, 98, 98), (92, 96, 106)
W, H = 1280, 720
PIC = (24, 56, 24 + 800, 56 + 450)


def base():
    d = json.loads((HERE / 'scenes' / '02_loop.scene.json').read_text(encoding='utf-8'))
    d.pop('motionFx', None)
    return d


def run_cli(doc, steps, t=0.0, **extra):
    with tempfile.NamedTemporaryFile('w', suffix='.json', delete=False) as f:
        json.dump({'doc': doc, 'steps': steps, 't': t, **extra}, f)
    out = subprocess.run([CLI, f.name], capture_output=True, check=True, text=True).stdout
    Path(f.name).unlink()
    return json.loads(out)


def picture(doc, t):
    job = render.Job(core.load_scene(copy.deepcopy(doc)))
    a = job.alpha_frame(int(round(t * job.fps))).astype(np.float64) / 255.0
    bg = np.zeros(a.shape[:2] + (3,)) + np.array([22, 30, 40])
    bg[::40, :, :] += 6
    bg[:, ::40, :] += 6
    out = a[:, :, :3] * a[:, :, 3:4] * 255 + bg * (1 - a[:, :, 3:4])
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).resize((800, 450), Image.LANCZOS)


class Shot:
    def __init__(self, title):
        self.im = Image.new('RGB', (W, H), BG)
        self.d = ImageDraw.Draw(self.im)
        self.d.text((24, 22), title, font=FB, fill=TEXT)
        self.px = 856
        self.y = 56

    def put_picture(self, pic):
        self.im.paste(pic, PIC[:2])
        self.d.rectangle(PIC, outline=BORDER)

    def panel_begin(self, name):
        self.d.rounded_rectangle((self.px - 12, 40, W - 20, H - 24), 8, fill=PANEL, outline=BORDER)
        self.d.text((self.px, 50), name, font=FB, fill=TEXT)
        self.y = 78

    def text(self, s, color=TEXT, font=None, wrap=44, dy=4):
        for line in textwrap.wrap(s, wrap) or ['']:
            self.d.text((self.px, self.y), line, font=font or F[12], fill=color)
            self.y += 16
        self.y += dy

    def button(self, x, label, on=True, w=None):
        w = w or 12 + len(label) * 8
        self.d.rounded_rectangle((x, self.y, x + w, self.y + 26), 4, fill=PANEL2 if on else PANEL, outline=BORDER)
        self.d.text((x + w / 2, self.y + 13), label, font=F[12], fill=TEXT if on else OFF, anchor='mm')
        return x + w + 6

    def field(self, label, value, unit, lo, hi, default):
        self.d.text((self.px, self.y), label, font=F[12], fill=DIM)
        self.y += 16
        self.d.rounded_rectangle((self.px, self.y, self.px + 300, self.y + 24), 4, fill=PANEL2, outline=BORDER)
        frac = 0 if hi == lo else max(0, min(1, (value - lo) / (hi - lo)))
        self.d.rounded_rectangle((self.px, self.y, self.px + max(6, 300 * frac), self.y + 24), 4, fill=(52, 80, 120))
        self.d.text((self.px + 8, self.y + 12), f'{value:g}{" " + unit if unit else ""}', font=F[12], fill=TEXT, anchor='lm')
        self.d.text((self.px + 292, self.y + 12), f'default {default:g}', font=F[11], fill=DIM, anchor='rm')
        self.y += 32

    def save(self, name):
        self.im.save(OUT / name)
        print('wrote', OUT / name)


def motion_list(s, items, selected=None):
    for it in items:
        on = it['enabled']
        h = 20 + 16 * len(textwrap.wrap(it['label'], 40))
        self_y = s.y
        if it['id'] == selected:
            s.d.rounded_rectangle((s.px - 6, self_y - 2, W - 34, self_y + h), 4, fill=PANEL2)
        s.d.ellipse((s.px, self_y + 4, s.px + 12, self_y + 16), outline=ACCENT if on else OFF, width=2)
        for line in textwrap.wrap(it['label'], 40):
            s.d.text((s.px + 22, self_y + 4), line, font=F[12], fill=TEXT if on else OFF)
            self_y += 16
        s.d.text((W - 48, s.y + 4), 'x', font=F[13], fill=DIM)
        s.y += h + 2


def sliders(s, panel):
    s.text(panel['title'], font=FB)
    for sl in panel['sliders']:
        s.field(sl['label'], sl['value'], sl['unit'], sl['min'], sl['max'], sl['default'])
        s.text(sl['tooltip'], color=DIM, font=F[11], wrap=52, dy=2)
    for ch in panel['choices']:
        cur = next(o for o in ch['options'] if o['id'] == ch['value'])
        s.d.text((s.px, s.y), ch['label'], font=F[12], fill=DIM)
        s.y += 16
        s.d.rounded_rectangle((s.px, s.y, s.px + 300, s.y + 24), 4, fill=PANEL2, outline=BORDER)
        s.d.text((s.px + 8, s.y + 12), cur['label'] + '  v', font=F[12], fill=TEXT, anchor='lm')
        s.y += 30
        s.text(cur['tooltip'], color=DIM, font=F[11], wrap=52, dy=2)
    x = s.px
    if any(sl['field'] == 'seed' for sl in panel['sliders']):
        x = s.button(x, 'Shuffle')
    s.button(x, 'Reset')
    s.y += 32


# --- 1. the right-click menu -------------------------------------------------------------------------
doc = base()
r = run_cli(doc, [], target='title.transform.position')
s = Shot('Right-click a property > Add Motion (title position, which has keys)')
s.put_picture(picture(doc, 0.5))
mx, my = PIC[0] + 360, PIC[1] + 170
entries = {e['kind']: e for e in r['menu']['entries']}
s.d.rounded_rectangle((mx, my, mx + 270, my + 214), 6, fill=PANEL, outline=BORDER)
yy = my + 8
for kind, label, header in [(None, 'Add Motion', True), ('wiggle', 'Wiggle', False), ('loop', 'Loop', False), ('link', 'Link to...', False),
                            (None, 'More', True), ('delay', 'Delay', False)]:
    if header:
        s.d.text((mx + 12, yy + 4), label, font=F[11], fill=DIM)
    else:
        e = entries[kind]
        s.d.text((mx + 24, yy + 4), label, font=F[13], fill=TEXT if e['enabled'] else OFF)
        s.d.text((mx + 112, yy + 6), e['summary'][:26] + ('...' if len(e['summary']) > 26 else ''), font=F[11], fill=DIM)
    yy += 28
s.panel_begin('Motion')
s.text(r.get('empty', ''), color=DIM)
s.text('Property: title position (title.transform.position)', color=DIM)
x = s.px
for k in ('wiggle', 'loop', 'link'):
    x = s.button(x, {'wiggle': 'Wiggle', 'loop': 'Loop', 'link': 'Link to...'}[k], entries[k]['enabled'])
s.save('01_add_motion_menu.png')

# the same menu on a property that has no keys: Loop is greyed out with its reason
r2 = run_cli(doc, [], target='plate.transform.opacity')
loop = next(e for e in r2['menu']['entries'] if e['kind'] == 'loop')
assert not loop['enabled'] and loop['reason']
s = Shot('Loop is off on a property with no movement, and says why (plate opacity)')
s.put_picture(picture(doc, 0.5))
s.d.rounded_rectangle((mx, my, mx + 330, my + 214), 6, fill=PANEL, outline=BORDER)
yy = my + 8
for kind, label, header in [(None, 'Add Motion', True), ('wiggle', 'Wiggle', False), ('loop', 'Loop', False), ('link', 'Link to...', False),
                            (None, 'More', True), ('delay', 'Delay', False)]:
    if header:
        s.d.text((mx + 12, yy + 4), label, font=F[11], fill=DIM)
    else:
        e = {e['kind']: e for e in r2['menu']['entries']}[kind]
        s.d.text((mx + 24, yy + 4), label, font=F[13], fill=TEXT if e['enabled'] else OFF)
    yy += 28
s.d.rounded_rectangle((mx + 20, my + 240, mx + 560, my + 300), 4, fill=PANEL2, outline=BORDER)
for i, line in enumerate(textwrap.wrap(loop['reason'], 62)):
    s.d.text((mx + 30, my + 252 + i * 16), line, font=F[12], fill=TEXT)
s.panel_begin('Motion')
s.text('The tooltip of the greyed-out Loop entry is the sentence shown beside the menu.', color=DIM)
s.save('02_loop_off_with_reason.png')

# --- 2. wiggle panel ----------------------------------------------------------------------------------
steps = [{'tool': 'add_scene_wiggle', 'args': {'target': 'title.transform.position'}}]
r = run_cli(base(), steps, t=0.8, target='title.transform.position', panel='wiggle', id='wiggle')
assert not r['errors'], r['errors']
s = Shot('Wiggle: one click, sensible numbers (a position starts at 12 px, 2 times a second)')
s.put_picture(picture(r['doc'], 0.8))
s.panel_begin('Motion')
motion_list(s, r['items'], 'wiggle')
sliders(s, r['panel'])
s.save('03_wiggle_panel.png')

# --- 3. loop + link + badges + pickwhip -------------------------------------------------------------
steps = [{'tool': 'add_scene_wiggle', 'args': {'target': 'title.transform.position', 'freq_hz': 3, 'amount': 8}},
         {'tool': 'add_scene_loop', 'args': {'target': 'bar.transform.scale', 'mode': 'pingpong'}},
         {'tool': 'add_scene_link', 'args': {'target': 'subtitle.transform.opacity', 'source': 'bar.transform.scale.x', 'scale': 0.5, 'offset': 0.25}}]
r = run_cli(base(), steps, t=1.1, target='bar.transform.opacity', panel='link', id='link')
assert not r['errors'], r['errors']
s = Shot('Motion list with plain sentences, badges and the link panel')
s.put_picture(picture(r['doc'], 1.1))
s.d.text((PIC[0], PIC[3] + 12), 'Badges next to animated properties: ' + '   '.join(f'{k.split(".")[0]}.{k.split(".")[-1]}: {", ".join(v)}' for k, v in r['badges'].items()),
         font=F[12], fill=DIM)
s.panel_begin('Motion')
motion_list(s, r['items'], 'link')
sliders(s, r['panel'])
s.save('04_loop_link_badges.png')

# --- 4. the pick whip ---------------------------------------------------------------------------------
steps = [{'tool': 'add_scene_link', 'args': {'target': 'subtitle.transform.opacity', 'source': 'bar.transform.opacity'}}]
r = run_cli(base(), steps, target='bar.transform.opacity')
s = Shot('Pick whip: "Link to..." lists every property; a loop or the property itself is greyed out with the reason')
s.put_picture(picture(r['doc'], 0.5))
s.d.rounded_rectangle((PIC[0] + 40, PIC[1] + 20, PIC[0] + 560, PIC[1] + 420), 6, fill=PANEL, outline=BORDER)
s.d.text((PIC[0] + 52, PIC[1] + 30), 'Pick the property that bar.transform.opacity should follow.', font=F[12], fill=TEXT)
yy = PIC[1] + 56
shown = 0
for c in r['pickwhip']:
    if shown >= 11 and c['ok']:
        continue
    s.d.text((PIC[0] + 52, yy), f"{c['label']}  ({c['path']})", font=F[12], fill=TEXT if c['ok'] else OFF)
    if not c['ok']:
        s.d.text((PIC[0] + 52, yy + 14), textwrap.shorten(c['reason'], 74), font=F[11], fill=RED)
        yy += 14
    yy += 22
    shown += 1
    if yy > PIC[1] + 400:
        break
s.panel_begin('Motion')
s.text('Greyed rows show the loader\'s own reason as a tooltip.', color=DIM)
s.save('05_pickwhip.png')

# --- 5. empty state and a refusal ------------------------------------------------------------------
r = run_cli(base(), [], target='title.transform.position')
s = Shot('Empty state')
s.put_picture(picture(base(), 0.5))
s.panel_begin('Motion')
s.text(r['empty'], color=DIM)
s.text('Property: title position (title.transform.position)', color=DIM)
x = s.px
for k in ('Wiggle', 'Loop', 'Link to...'):
    x = s.button(x, k)
s.save('06_empty_state.png')

steps = [{'tool': 'add_scene_link', 'args': {'target': 'subtitle.transform.opacity', 'source': 'bar.transform.opacity'}},
         {'tool': 'add_scene_link', 'args': {'target': 'bar.transform.opacity', 'source': 'subtitle.transform.opacity'}}]
r = run_cli(base(), steps)
assert len(r['errors']) == 1
s = Shot('A refused edit changes nothing and says why in one sentence')
s.put_picture(picture(r['doc'], 0.5))
s.panel_begin('Motion')
motion_list(s, r['items'])
s.text(r['errors'][0]['error'], color=RED)
s.save('07_refused_cycle.png')
