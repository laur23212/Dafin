#!/usr/bin/env python3 -I
"""Count opaque-black and fully transparent frames in an export (or in PNG files).

usage: python3 -I count_black_frames.py <video-or-png> [more.png ...]
A video is decoded to RGBA with ffmpeg (needs ffmpeg on PATH; use an alpha-capable export such as
ProRes 4444). Prints per-class frame indices; exit 1 if any opaque-black frame exists. An
"opaque-black" frame has every pixel alpha 255 and RGB 0 (the failure in AEL12 indices 30-44, 80-94).
"""
import subprocess, sys, json

def classify(rgba: bytes):
    px = memoryview(rgba)
    a = px[3::4]; r = px[0::4]; g = px[1::4]; b = px[2::4]
    if all(v == 255 for v in a) and not any(r) and not any(g) and not any(b): return "opaque_black"
    if not any(a): return "transparent"
    return "content"

def video_frames(path):
    p = json.loads(subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "v:0",
        "-show_entries", "stream=width,height", "-of", "json", path]))["streams"][0]
    w, h = p["width"], p["height"]
    proc = subprocess.Popen(["ffmpeg", "-v", "error", "-i", path, "-f", "rawvideo", "-pix_fmt", "rgba", "-"],
                            stdout=subprocess.PIPE)
    n = w * h * 4
    while True:
        buf = proc.stdout.read(n)
        if len(buf) < n: break
        yield buf

def png_frames(paths):
    from PIL import Image
    for p in paths: yield Image.open(p).convert("RGBA").tobytes()

def main(args):
    frames = png_frames(args) if all(a.lower().endswith(".png") for a in args) else video_frames(args[0])
    idx = {"opaque_black": [], "transparent": [], "content": []}
    total = 0
    for i, f in enumerate(frames):
        idx[classify(f)].append(i); total += 1
    print(f"frames={total} content={len(idx['content'])} transparent={len(idx['transparent'])} opaque_black={len(idx['opaque_black'])}")
    for k in ("opaque_black", "transparent"):
        if idx[k]: print(k, idx[k])
    return 1 if idx["opaque_black"] else 0

if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
