#!/usr/bin/env python3
"""Writes the small OpenEXR / Radiance pictures tst_hdrimage reads (71x45 so every block and 4x4
cell has an edge). Needs `pip install OpenEXR numpy` (the classic Python API). The values are a
formula, repeated in tst_hdrimage.cpp, so no reference file has to be stored."""
import math, struct, sys
import numpy as np
import OpenEXR, Imath

W, H = 71, 45

def value(x, y, c):
    if c == 0: return 0.02 + 8.0 * (x / (W - 1)) ** 2
    if c == 1: return 0.5 * y / (H - 1) + 0.25 * math.sin(x * 0.3) + 0.3
    if c == 2: return 1.5 * (1 + math.cos(0.2 * (x + y))) / 2
    return (x + y) / (W + H - 2)

def plane(c, dtype):
    return np.array([[value(x, y, c) for x in range(W)] for y in range(H)], dtype=dtype)

def write_exr(name, comp, ptype, names=("R", "G", "B")):
    dt = np.float16 if ptype == "half" else np.float32
    pt = Imath.PixelType(Imath.PixelType.HALF if ptype == "half" else Imath.PixelType.FLOAT)
    hdr = OpenEXR.Header(W, H)
    hdr["compression"] = Imath.Compression(getattr(Imath.Compression, comp + "_COMPRESSION"))
    hdr["channels"] = {n: Imath.Channel(pt) for n in names}
    out = OpenEXR.OutputFile(name, hdr)
    index = {"R": 0, "G": 1, "B": 2, "A": 3, "Y": 1}
    out.writePixels({n: plane(index[n], dt).tobytes() for n in names})
    out.close()

for comp in ("NO", "RLE", "ZIPS", "ZIP", "PIZ", "PXR24", "B44", "B44A", "DWAA"):
    write_exr("half_%s.exr" % comp.lower(), comp, "half")
for comp in ("ZIP", "PIZ", "PXR24", "NO"):
    write_exr("float_%s.exr" % comp.lower(), comp, "float")
write_exr("rgba_half_zip.exr", "ZIP", "half", ("A", "B", "G", "R"))
write_exr("gray_half_zip.exr", "ZIP", "half", ("Y",))

def rgbe(r, g, b):
    m = max(r, g, b)
    if m < 1e-32: return (0, 0, 0, 0)
    f, e = math.frexp(m)
    s = f * 256.0 / m
    return (int(r * s), int(g * s), int(b * s), e + 128)

def write_hdr(name, rle, flip_y=False):
    with open(name, "wb") as f:
        f.write(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n")
        f.write(("%sY %d +X %d\n" % ("+" if flip_y else "-", H, W)).encode())
        rows = range(H - 1, -1, -1) if flip_y else range(H)
        for y in rows:
            px = [rgbe(value(x, y, 0), value(x, y, 1), value(x, y, 2)) for x in range(W)]
            if not rle:
                f.write(b"".join(bytes(p) for p in px)); continue
            f.write(bytes([2, 2, W >> 8, W & 255]))
            for c in range(4):
                data = bytes(p[c] for p in px); i = 0
                while i < W:
                    j = i
                    while j + 1 < W and data[j + 1] == data[i] and j - i < 126: j += 1
                    if j - i >= 2:
                        f.write(bytes([128 + j - i + 1, data[i]])); i = j + 1
                    else:
                        n = min(W - i, 100); f.write(bytes([n]) + data[i:i + n]); i += n

write_hdr("radiance_rle.hdr", True)
write_hdr("radiance_flat.hdr", False)
write_hdr("radiance_flipy.hdr", True, flip_y=True)
print("ok")
