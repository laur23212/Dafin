"""Renders a contact sheet of mock editor windows for the given theme folders."""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(__file__))
from colors import mix  # noqa: E402

BUNDLED = sys.argv[1]
OUT = sys.argv[2]
IDS = sys.argv[3].split(',')
COLS = int(sys.argv[4]) if len(sys.argv) > 4 else 4

W, H = 480, 300
try:
    FONT = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 13)
    FONT_S = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 10)
except OSError:
    FONT = FONT_S = ImageFont.load_default()

BUILTIN = os.path.join(os.path.dirname(os.path.abspath(BUNDLED)))


def load(name):
    path = os.path.join(BUNDLED, name, 'theme.json')
    if not os.path.exists(path):
        path = os.path.join(BUILTIN, name + '.json')
    with open(path) as f:
        doc = json.load(f)
    pal = {}
    if doc.get('extends'):
        pal.update(load(doc['extends'])[0])
    pal.update(doc.get('palette', {}))
    return pal, doc


def c(v):
    v = v.lstrip('#')
    if len(v) == 8:
        a = int(v[:2], 16)
        return tuple(int(v[i:i + 2], 16) for i in (2, 4, 6)) + (a,)
    return tuple(int(v[i:i + 2], 16) for i in (0, 2, 4)) + (255,)


def grad(draw_img, box, top, bottom, radius, horizontal=False):
    x0, y0, x1, y1 = box
    w, h = int(x1 - x0), int(y1 - y0)
    g = Image.new('RGBA', (w, h))
    gd = ImageDraw.Draw(g)
    n = w if horizontal else h
    for i in range(n):
        col = mix(top, bottom, i / max(1, n - 1))
        if horizontal:
            gd.line([(i, 0), (i, h)], fill=c(col))
        else:
            gd.line([(0, i), (w, i)], fill=c(col))
    mask = Image.new('L', (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], radius=radius, fill=255)
    draw_img.paste(g, (int(x0), int(y0)), mask)


def tile(name):
    p, doc = load(name)
    img = Image.new('RGBA', (W, H), c(p['appBackground']))
    d = ImageDraw.Draw(img)
    r = 9
    # title bar + header
    d.rectangle([0, 0, W, 22], fill=c(p['panelBackground']))
    d.text((10, 4), 'Dafin', fill=c(p['foreground']), font=FONT_S)
    d.line([(0, 22), (W, 22)], fill=c(p['border']))
    grad(img, (W - 92, 28, W - 12, 48), p['exportGradientTop'], p['exportGradientBottom'], 10, True)
    d.text((W - 72, 31), 'Export', fill=c(p['primaryForeground']), font=FONT_S)
    # assets panel
    grad(img, (8, 56, 168, 176), mix(p['panelBackground'], '#FFFFFF', 0.04), mix(p['panelBackground'], '#000000', 0.06), r)
    d.rounded_rectangle([8, 56, 168, 176], radius=r, outline=c(p['panelBorder']))
    for i in range(6):
        x = 18 + (i % 3) * 49
        y = 68 + (i // 3) * 52
        d.rounded_rectangle([x, y, x + 42, y + 34], radius=6, fill=c(p['raisedBackground']))
        if i == 0:
            d.rounded_rectangle([x, y, x + 42, y + 34], radius=6, outline=c(p['primary']), width=2)
        d.rectangle([x + 4, y + 38, x + 34, y + 42], fill=c(mix(p['mutedForeground'], p['panelBackground'], 0.4)))
    # preview
    d.rounded_rectangle([176, 56, 472, 176], radius=r, fill=c(p['panelBackground']), outline=c(p['panelBorder']))
    d.rectangle([206, 64, 442, 154], fill=c(p['previewLetterbox']))
    d.rectangle([236, 66, 412, 152], fill=(70, 90, 120, 255))
    # slider in preview footer
    d.rounded_rectangle([196, 162, 452, 166], radius=2, fill=c(p['sliderTrack']))
    grad(img, (196, 162, 330, 167), p['primary'], p['exportGlow'], 2, True)
    d.ellipse([324, 158, 336, 170], fill=(255, 255, 255, 255), outline=c(p['primary']))
    # properties-ish text lines
    d.text((16, 60), '', fill=c(p['foreground']), font=FONT_S)
    # timeline
    d.rounded_rectangle([8, 184, 472, 292], radius=r, fill=c(p['panelBackground']), outline=c(p['panelBorder']))
    d.rectangle([9, 185, 471, 200], fill=c(mix(p['panelBackground'], p['raisedBackground'], 0.6)))
    for t in range(0, 460, 40):
        d.line([(12 + t, 194), (12 + t, 200)], fill=c(p['mutedForeground']))
    clipv = p.get('clipVideoPlaceholder', '#334')
    d.rounded_rectangle([60, 208, 300, 238], radius=5, fill=c('#3E6BB0'))
    d.rounded_rectangle([110, 244, 380, 262], radius=5, fill=c(p.get('clipAudio', '#2BB884')))
    d.rounded_rectangle([200, 268, 280, 284], radius=5, fill=c(p.get('clipText', '#C99A3A')))
    d.line([(230, 186), (230, 290)], fill=c(p['primary']), width=2)
    d.text((16, 210), 'V1', fill=c(p['mutedForeground']), font=FONT_S)
    d.text((16, 246), 'A1', fill=c(p['mutedForeground']), font=FONT_S)
    # menu card + switch
    d.rounded_rectangle([300, 100, 420, 150], radius=10, fill=c(p['raisedBackground']), outline=c(p['panelBorder']))
    d.text((312, 106), 'Split clip', fill=c(p['foreground']), font=FONT_S)
    d.rounded_rectangle([306, 122, 414, 140], radius=6, fill=c(p['popoverHover']))
    d.text((312, 125), 'Detach audio', fill=c(p['foreground']), font=FONT_S)
    grad(img, (130, 30, 160, 46), p['exportGradientTop'], p['exportGradientBottom'], 8, True)
    d.ellipse([146, 32, 158, 44], fill=(255, 255, 255, 255))
    d.text((12, 32), 'Project 1', fill=c(p['foreground']), font=FONT)
    d.text((72, 33), '· saved', fill=c(p['mutedForeground']), font=FONT_S)
    return img


def main():
    tiles = [(i, tile(i)) for i in IDS]
    rows = (len(tiles) + COLS - 1) // COLS
    sheet = Image.new('RGB', (COLS * (W + 16) + 16, rows * (H + 40) + 16), (245, 245, 245))
    d = ImageDraw.Draw(sheet)
    for k, (name, t) in enumerate(tiles):
        x = 16 + (k % COLS) * (W + 16)
        y = 16 + (k // COLS) * (H + 40)
        sheet.paste(t, (x, y))
        d.text((x, y + H + 6), name.replace('dafin-premium-', ''), fill=(20, 20, 20), font=FONT)
    sheet.save(OUT, quality=88)


main()
