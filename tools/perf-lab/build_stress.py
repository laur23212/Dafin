"""Build the media-free stress project (mirrors the earlier chats' worst case).

20 tracks: 12 shape tracks x 35 shapes (420) + 8 text tracks x 60 titles (480 stacked
titles) = 900 clips over 300 s at 1080p30, and 880 keyframes (2 per shape on x, 40 on title
opacity). Saved to C:\\perf\\projects\\stress-900.drift, then a variant with one keyframed
mask to stress-900-mask.drift.
"""
import sys, json, os, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dmcp import Client

OUT = r"C:\perf\projects\stress-900.drift"
OUT_MASK = r"C:\perf\projects\stress-900-mask.drift"
SHAPE_TRACKS, SHAPES_PER = 12, 35
TEXT_TRACKS, TITLES_PER = 8, 60
SHAPES = ["rectangle", "ellipse", "triangle", "star", "rounded-rectangle", "circle"]
c = Client()


def ok(res, what):
    out, ms = res
    if not (isinstance(out, dict) and out.get("ok", True) is not False):
        raise SystemExit(f"{what} failed: {json.dumps(out)[:800]}")
    return out


def batches(ops, what, size=50):
    for i in range(0, len(ops), size):
        ok(c.tool("apply", {"ops": ops[i:i + size]}), f"{what} {i}")


t0 = time.time()
ok(c.tool("new_project", {"width": 1920, "height": 1080, "fps": 30}), "new_project")
shape_ids = {s["id"] for s in ok(c.tool("list_shapes", {}), "shapes")["shapes"]}
SHAPES = [s for s in SHAPES if s in shape_ids] or sorted(shape_ids)[:4]

for k in range(SHAPE_TRACKS):
    ok(c.tool("add_track", {"type": "shape"}), "add shape track")
    batches([{"tool": "add_shape", "args": {"shape": SHAPES[(k + i) % len(SHAPES)], "at": i * 8.5, "track": 0}}
             for i in range(SHAPES_PER)], f"shapes t{k}")
print(f"shapes done {time.time() - t0:.0f}s")

for k in range(TEXT_TRACKS):
    ok(c.tool("add_track", {"type": "text"}), "add text track")
    first = ok(c.tool("add_text", {"text": f"T{k}-0", "at": 0}), "first title")
    if first.get("track") != 0:
        raise SystemExit(f"title went to track {first.get('track')}, expected 0")
    batches([{"tool": "add_text", "args": {"text": f"T{k}-{i}", "at": i * 5.0}} for i in range(1, TITLES_PER)],
            f"titles t{k}")
print(f"titles done {time.time() - t0:.0f}s")

info = ok(c.tool("inspect", {}), "inspect")
tracks = [(tk["i"], tk["type"], tk["clips"]) for tk in info["tracks"]]
print("tracks:", tracks)
text_tracks = [i for i, ty, n in tracks if ty == "text"]
shape_tracks = [i for i, ty, n in tracks if ty == "shape"]

kf = []
for tr in shape_tracks:
    for i in range(SHAPES_PER):
        s = i * 8.5
        kf += [{"tool": "set_keyframe", "args": {"track": tr, "index": i, "prop": "x", "at": s, "value": 100}},
               {"tool": "set_keyframe", "args": {"track": tr, "index": i, "prop": "x", "at": s + 4.5, "value": 1400}}]
for j in range(20):
    tr = text_tracks[j % len(text_tracks)]
    s = j * 5.0
    kf += [{"tool": "set_keyframe", "args": {"track": tr, "index": j, "prop": "opacity", "at": s, "value": 0}},
           {"tool": "set_keyframe", "args": {"track": tr, "index": j, "prop": "opacity", "at": s + 1, "value": 1}}]
batches(kf, "keyframes")
print(f"keyframes ({len(kf)}) done {time.time() - t0:.0f}s")

ok(c.tool("save_project", {"path": OUT}), "save")
time.sleep(8)
info = ok(c.tool("inspect", {}), "inspect")
print(json.dumps({k: info.get(k) for k in ("path", "dirty", "dur", "clips", "fps")}), info.get("undo"))

# Mask variant: one shape clip with a keyframed rectangle mask.
tr = shape_tracks[0]
ok(c.tool("apply", {"ops": [{"tool": "set_mask", "args": {"track": tr, "index": 0,
                                                          "mask": {"shape": "rectangle", "x": 0.1, "y": 0.1, "w": 0.5, "h": 0.5, "feather": 20}}}]}), "mask")
ok(c.tool("apply", {"ops": [{"tool": "set_keyframe", "args": {"track": tr, "index": 0, "prop": "mask.x", "at": t, "value": v}}
                            for t, v in ((0, 0.0), (2.5, 0.5), (5, 0.0))]}), "mask keys")
ok(c.tool("save_project", {"path": OUT_MASK, "saveAs": True}), "save mask")
time.sleep(8)
info = ok(c.tool("inspect", {}), "inspect")
print(json.dumps({k: info.get(k) for k in ("path", "dirty", "clips")}))
print(f"total {time.time() - t0:.0f}s")
