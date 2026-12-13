#!/usr/bin/env python3
"""Draws the Windows installer's artwork in the Dafin Premium look (installer/windows/art/).

Colours are those of resources/themes/bundled/dafin-premium/theme.json. Run from anywhere:
    python3 tools/installer-art/generate.py        (needs Pillow)
"""
import math
import random
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "installer" / "windows" / "art"
FONTS = ROOT / "resources" / "fonts"

BACKGROUND = (0x0A, 0x0E, 0x18)
PANEL = (0x11, 0x17, 0x26)
CARD_TOP = (0x1B, 0x23, 0x37)
CARD_BOTTOM = (0x0E, 0x13, 0x1F)
BORDER = (0x2C, 0x36, 0x50)
TRACK = (0x23, 0x2C, 0x42)
FOREGROUND = (0xF4, 0xF7, 0xFB)
MUTED = (0x8C, 0x97, 0xAD)
GREEN = (0x30, 0xC4, 0x8D)
BLUE = (0x3E, 0x9B, 0xFF)

# Image area sizes by display scale (100 % to 250 %), from the Inno Setup help.
SIDE_SIZES = [(202, 386), (269, 515), (336, 643), (403, 772), (430, 824), (498, 953), (534, 1022)]
SMALL_SIZES = [58, 77, 97, 116, 124, 143, 159]
BACK_SIZES = [(596, 432), (745, 540), (894, 648), (1192, 864), (1630, 1148)]


def gradient(size, start, end, horizontal=False):
    ramp = Image.linear_gradient("L")
    if horizontal:
        ramp = ramp.transpose(Image.Transpose.ROTATE_90)
    mask = ramp.resize(size, Image.Resampling.BILINEAR)
    return Image.composite(Image.new("RGB", size, end), Image.new("RGB", size, start), mask)


def glow(image, centre, radius, colour, strength):
    """A soft round light of the given colour; centre and radius in pixels."""
    spot = Image.radial_gradient("L").point(lambda v: int(max(0, 1 - v / 128) ** 2 * 255 * strength))
    mask = Image.new("L", image.size, 0)
    mask.paste(spot.resize((radius * 2, radius * 2)), (centre[0] - radius, centre[1] - radius))
    return Image.composite(Image.new("RGB", image.size, colour), image, mask)


def rounded_mask(size, radius):
    big = Image.new("L", (size[0] * 4, size[1] * 4), 0)
    ImageDraw.Draw(big).rounded_rectangle([0, 0, big.width - 1, big.height - 1], radius * 4, fill=255)
    return big.resize(size, Image.Resampling.LANCZOS)


def logo(size):
    return Image.open(ROOT / "Drift_icon.png").convert("RGBA").resize((size, size), Image.Resampling.LANCZOS)


def back(width, height):
    """Behind every page: dim on purpose, the setup's own text is drawn on top of it."""
    image = gradient((width, height), BACKGROUND, PANEL)
    image = glow(image, (width, 0), int(width * 0.55), BLUE, 0.16)
    image = glow(image, (0, height), int(width * 0.50), GREEN, 0.11)
    line = max(2, round(height / 180))
    image.paste(gradient((width, line), GREEN, BLUE, horizontal=True), (0, 0))
    return image


def side(width, height):
    """The left panel of the welcome and finished pages: a rounded Premium card."""
    s = width / 202
    image = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    inset = round(8 * s)
    card_size = (width - 2 * inset, height - 2 * inset)
    radius = round(18 * s)

    card = gradient(card_size, CARD_TOP, CARD_BOTTOM)
    card = glow(card, (card_size[0] // 2, round(card_size[1] * 0.36)), round(110 * s), BLUE, 0.24)
    card = glow(card, (round(card_size[0] * 0.2), card_size[1]), round(130 * s), GREEN, 0.20)

    border = Image.new("RGB", card_size, BORDER)
    edge = max(1, round(s))
    inner = Image.new("L", card_size, 0)
    inner.paste(rounded_mask((card_size[0] - 2 * edge, card_size[1] - 2 * edge), radius - edge), (edge, edge))
    card = Image.composite(card, border, inner)
    image.paste(card, (inset, inset), rounded_mask(card_size, radius))

    mark = logo(round(104 * s))
    image.alpha_composite(mark, ((width - mark.width) // 2, round(86 * s)))

    draw = ImageDraw.Draw(image)
    title = ImageFont.truetype(str(FONTS / "InterUI-SemiBold.ttf"), round(30 * s))
    small = ImageFont.truetype(str(FONTS / "InterUI-Regular.ttf"), round(12 * s))
    draw.text((width / 2, 224 * s), "Dafin", font=title, fill=FOREGROUND, anchor="mm")
    draw.text((width / 2, 251 * s), "Video editor", font=small, fill=MUTED, anchor="mm")

    pill = (round(48 * s), max(3, round(5 * s)))
    image.paste(gradient(pill, GREEN, BLUE, horizontal=True),
                ((width - pill[0]) // 2, round(272 * s)), rounded_mask(pill, pill[1] // 2))
    return image


def progress(colour_from, colour_to):
    """One stretched strip with rounded ends, for the install progress bar."""
    size = (834, 20)
    image = gradient(size, colour_from, colour_to, horizontal=True).convert("RGBA")
    image.putalpha(rounded_mask(size, size[1] // 2))
    return image


# The fireworks colours of the in-app update window, in UpdateSafety.cpp.
SPARKS = ["#F8B81C", "#E5484D", "#3E9BFF", "#30C48D", "#B26BFF", "#FF7AC6", "#FFE9A8"]
FRAMES, FPS = 44, 10


def fireworks(width, height):
    """The finished page's card with the show on it, one picture per tenth of a second.

    Same rules as the update window (rocket times, 0.75 s climb, trails, drag, gravity), scaled to
    the card. The seed is fixed, so every run draws the same show."""
    dice = random.Random(7)
    s = width / 202
    card = side(width, height)
    inside = rounded_mask((width - 2 * round(8 * s), height - 2 * round(8 * s)), round(18 * s))
    clip = Image.new("L", card.size, 0)
    clip.paste(inside, (round(8 * s), round(8 * s)))
    times = [0.0, 0.3, 0.62, 0.95, 1.25, 1.6, 1.95, 2.4]
    rockets = [{"at": at, "t": 0.0, "done": False, "colour": dice.choice(SPARKS),
                "x": 202 * (0.2 + 0.6 * (((i * 5) % 8) + dice.random()) / 8),
                "top": 386 * (0.08 + dice.random() * 0.3)} for i, at in enumerate(times)]
    sparks, pictures = [], []
    step = 1 / 30
    for tick in range(FRAMES * 30 // FPS):
        now = tick * step
        layer = Image.new("RGBA", (width * 2, height * 2), (0, 0, 0, 0))
        draw = ImageDraw.Draw(layer)

        def dot(x, y, size, colour):
            r = size * s
            draw.ellipse([2 * x * s - r, 2 * y * s - r, 2 * x * s + r, 2 * y * s + r], fill=colour)

        for rocket in rockets:
            if rocket["done"] or now < rocket["at"]:
                continue
            rocket["t"] += step / 0.75
            if rocket["t"] >= 1:
                rocket["done"] = True
                speed = 60 + dice.random() * 35
                for i in range(30):
                    angle = 2 * math.pi * i / 30 + (dice.random() - 0.5) * 0.25
                    v = speed * (0.75 + dice.random() * 0.35)
                    colour = rocket["colour"] if dice.randrange(5) else dice.choice(SPARKS)
                    life = 1.0 + dice.random() * 0.7
                    sparks.append([rocket["x"], rocket["top"], math.cos(angle) * v, math.sin(angle) * v,
                                   life, life, 2.6 + dice.random() * 1.6, 1.5, 55.0, colour])
                continue
            ease = 1 - (1 - rocket["t"]) ** 2
            y = 390 + (rocket["top"] - 390) * ease
            dot(rocket["x"], y, 4, rocket["colour"])
            if dice.randrange(2) == 0:
                sparks.append([rocket["x"], y + 3, dice.random() * 12 - 6, 18, 0.32, 0.32, 2.0, 0, 0, rocket["colour"]])
        for spark in sparks[:]:
            spark[4] -= step
            if spark[4] <= 0:
                sparks.remove(spark)
                continue
            slow = max(0.0, 1 - spark[7] * step)
            spark[2] *= slow
            spark[3] = spark[3] * slow + spark[8] * step
            spark[0] += spark[2] * step
            spark[1] += spark[3] * step
            alpha = int(255 * min(1.0, spark[4] / spark[5] * 1.4))
            dot(spark[0], spark[1], spark[6], spark[9] + f"{alpha:02X}")
        if tick % (30 // FPS) == 0:
            layer = layer.resize(card.size, Image.Resampling.LANCZOS)
            layer.putalpha(ImageChops.multiply(layer.getchannel("A"), clip))
            picture = card.copy()
            picture.alpha_composite(layer)
            pictures.append(picture)
    return pictures


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for width, height in SIDE_SIZES:
        side(width, height).save(OUT / f"side-{width}.png")
    for size in SMALL_SIZES:
        logo(size).save(OUT / f"small-{size}.png")
    for width, height in BACK_SIZES:
        back(width, height).save(OUT / f"back-{width}.png")
    progress(GREEN, BLUE).save(OUT / "progress-fill.png")
    progress(TRACK, TRACK).save(OUT / "progress-track.png")
    for number, picture in enumerate(fireworks(403, 772)):
        picture.save(OUT / f"fireworks-{number:02}.png")


if __name__ == "__main__":
    main()
