"""The drawn test face from tools/effectthumbs.cpp (makeFaceBase), with its exact anchors as uniforms.
No real person in it, so the pictures it makes can be committed.

face_base(size, angle_deg=0, aspect=1.0) -> (rgb uint8 array, uniforms dict)
angle rotates the whole picture (and anchors) about the centre; aspect > 1 makes it wider than tall
by stretching the canvas while keeping the face round, to check width-normalized lengths.
"""
import math
import numpy as np
from PIL import Image, ImageDraw


def _draw(S):
    SS = 4
    W = S * SS
    img = Image.new("RGB", (W, W))
    px = np.zeros((W, W, 3), np.float32)
    t = (np.arange(W)[:, None] + np.arange(W)[None, :]) / (2 * W)
    for c, (a, b) in enumerate(zip((38, 44, 62), (20, 22, 32))):
        px[:, :, c] = a + (b - a) * t
    img = Image.fromarray(px.astype(np.uint8))
    d = ImageDraw.Draw(img, "RGBA")
    k = W
    for i in range(-W, W * 2, int(k * 0.08)):
        d.line([(i, 0), (i + k, k)], fill=(255, 255, 255, 16), width=max(1, int(k * 0.012)))
    # skin: radial gradient approximated by concentric ellipses
    cx, cy, rx, ry = 0.5 * k, 0.5 * k, 0.26 * k, 0.32 * k
    mask = Image.new("L", (W, W))
    ImageDraw.Draw(mask).ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=255)
    yy, xx = np.mgrid[0:W, 0:W]
    r = np.hypot(xx - cx, yy - (cy - ry * 0.2)) / (ry * 1.4)
    r = np.clip(r, 0, 1)[:, :, None]
    skin = np.array((226, 186, 152), np.float32) * (1 - r) + np.array((178, 132, 104), np.float32) * r
    img = Image.composite(Image.fromarray(skin.astype(np.uint8)), img, mask)
    d = ImageDraw.Draw(img, "RGBA")
    eyeY, eyeDx, eyeR = 0.42 * k, 0.11 * k, 0.035 * k
    for s in (-1, 1):
        ex = cx + s * eyeDx
        d.ellipse([ex - eyeR * 1.7, eyeY - eyeR * 1.1, ex + eyeR * 1.7, eyeY + eyeR * 1.1], fill=(250, 250, 252))
        d.ellipse([ex - eyeR, eyeY - eyeR, ex + eyeR, eyeY + eyeR], fill=(60, 92, 120))
        d.ellipse([ex - eyeR * .45, eyeY - eyeR * .45, ex + eyeR * .45, eyeY + eyeR * .45], fill=(18, 18, 22))
        # brow arc: Qt angles are counter-clockwise from 3 o'clock; PIL's are clockwise.
        d.arc([ex - eyeR * 2, eyeY - eyeR * 2.6, ex + eyeR * 2, eyeY], start=-160, end=-20,
              fill=(78, 56, 44), width=int(k * 0.018))
    d.line([(cx, 0.47 * k), (cx - 0.02 * k, 0.55 * k)], fill=(150, 108, 84), width=int(k * 0.016))
    mY, mDx = 0.66 * k, 0.10 * k
    d.arc([cx - mDx, mY - 0.05 * k, cx + mDx, mY + 0.05 * k], start=20, end=160,
          fill=(150, 74, 74), width=int(k * 0.026))
    return img.resize((S, S), Image.LANCZOS)


def _ellipse(c, erx, ery, n, start):
    return [(c[0] + erx * math.cos(math.radians(start) + 2 * math.pi * i / n),
             c[1] + ery * math.sin(math.radians(start) + 2 * math.pi * i / n)) for i in range(n)]


def anchors():
    eyeY, mouthY = 0.42, 0.66
    a = {
        "LeftEye": (0.39, eyeY), "RightEye": (0.61, eyeY), "Nose": (0.5, 0.55),
        "Mouth": (0.5, mouthY), "MouthLeft": (0.4, mouthY), "MouthRight": (0.6, mouthY),
        "Chin": (0.5, 0.82), "Forehead": (0.5, 0.18), "Center": (0.5, 0.5),
        "CheekLeft": (0.35, 0.56), "CheekRight": (0.65, 0.56),
    }
    arrays = {
        "Oval": _ellipse((0.5, 0.5), 0.26, 0.32, 36, -90),
        "LipOuter": _ellipse((0.5, mouthY), 0.10, 0.045, 20, 180),
        "LipInner": _ellipse((0.5, mouthY), 0.075, 0.022, 20, 180),
        "EyeLeft": _ellipse((0.39, eyeY), 0.06, 0.038, 16, 0),
        "EyeRight": _ellipse((0.61, eyeY), 0.06, 0.038, 16, 180),
        "BrowLeft": _ellipse((0.39, eyeY - 0.075), 0.075, 0.018, 10, 180),
        "BrowRight": _ellipse((0.61, eyeY - 0.075), 0.075, 0.018, 10, 0),
    }
    return a, arrays


def face_base(size=256, angle_deg=0.0, aspect=1.0, contours=True):
    img = _draw(size)
    a, arrays = anchors()
    rad = math.radians(angle_deg)

    def tf(p):
        # rotate about centre in square space (positive = clockwise on screen, y down)
        x, y = p[0] - 0.5, p[1] - 0.5
        x, y = x * math.cos(rad) - y * math.sin(rad), x * math.sin(rad) + y * math.cos(rad)
        # place the square face into a canvas aspect x wider: x shrinks in uv
        return (0.5 + x / aspect, 0.5 + y)

    if angle_deg:
        img = img.rotate(-angle_deg, resample=Image.BICUBIC, fillcolor=(30, 33, 47))
    if aspect != 1.0:
        W = int(round(size * aspect))
        canvas = Image.new("RGB", (W, size), (30, 33, 47))
        canvas.paste(img, ((W - size) // 2, 0))
        img = canvas
    u = {"u_faceValid": 1.0, "u_faceAngle": rad, "u_faceEyeRadius": 0.035 / aspect,
         "u_faceRx": 0.26 / aspect, "u_faceRy": 0.32 / aspect}
    for k, p in a.items():
        q = tf(p)
        u[f"u_face{k}X"], u[f"u_face{k}Y"] = q
    if contours:
        u["u_faceHasContours"] = 1.0
        for k, pts in arrays.items():
            u[f"u_face{k}"] = [tf(p) for p in pts]
    else:
        u["u_faceHasContours"] = 0.0
    u["u_facePoseValid"] = 1.0
    u["u_faceYaw"] = 0.0
    u["u_facePitch"] = 0.0
    u["u_faceRoll"] = rad
    return np.array(img), u
