"""Build the 'real' media project from the SD-card copies in C:\\perf\\media.

1080p25 timeline: 11 camera clips (4K XAVC S) on a main track, 20 s each at most, with
crossfades; a picture-in-picture track of 6 more cuts with opacity keyframes; two speed
changes, a freeze frame, two effects and 12 titles. Saved to C:\\perf\\projects\\media-real.drift.
"""
import sys, json, glob, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dmcp import Client

OUT = r"C:\perf\projects\media-real.drift"
c = Client()


def ok(res, what):
    out, ms = res
    if not (isinstance(out, dict) and out.get("ok", True) is not False):
        raise SystemExit(f"{what} failed: {json.dumps(out)[:800]}")
    return out


def apply(ops, what):
    return ok(c.tool("apply", {"ops": ops}), what)


ok(c.tool("new_project", {"width": 1920, "height": 1080, "fps": 25}), "new_project")
paths = sorted(glob.glob(r"C:\perf\media\*.MP4"))
imp = ok(c.tool("import_media", {"paths": paths}), "import")
assets = ok(c.tool("list_assets", {}), "list_assets")["assets"]
print("assets:", [(a["name"], a.get("dur"), a.get("w"), a.get("h")) for a in assets])
assets.sort(key=lambda a: a["name"])

# Main track: sequential, each at most 20 s, placed and trimmed one at a time so an untrimmed
# clip never pushes the next one onto another track.
t = 0.0
main, durs = [], []
for a in assets:
    d = min(20.0, float(a.get("dur") or 20.0))
    r = ok(c.tool("place_clip", {"asset": a["id"], "at": t, "track": 0}), "place " + a["name"])
    ok(c.tool("set_duration", {"clip": r["id"], "duration": d}), "trim " + a["name"])
    if abs(float(r.get("placed", r.get("start", t))) - t) > 0.01 or r.get("track", 0) != 0:
        raise SystemExit(f"main clip landed wrong: {r}")
    main.append(r["id"]); durs.append((t, d)); t += d

# Picture-in-picture track above: 6 cuts, 10 s each, small in the corner, opacity keyframed.
ok(c.tool("add_track", {"type": "video"}), "add pip track")
pip = []
for i in range(6):
    s0 = 8.0 + i * 28.0
    r = ok(c.tool("place_clip", {"asset": assets[(i + 5) % len(assets)]["id"], "at": s0, "track": 0}), "pip")
    ok(c.tool("set_duration", {"clip": r["id"], "duration": 10.0}), "pip trim")
    pip.append(r["id"])
    apply([{"tool": "set_transform", "args": {"clip": r["id"], "x": 1340, "y": 60, "w": 520, "h": 293}}] +
          [{"tool": "set_keyframe", "args": {"clip": r["id"], "prop": "opacity", "at": s0 + dt, "value": v}}
           for dt, v in ((0, 0), (1, 1), (9, 1), (10, 0))], "pip style")

# Speed changes (a long source for 2x), effects, crossfades on the main track.
apply([{"tool": "set_clip_speed", "args": {"clip": main[9], "speed": 2.0}},
       {"tool": "set_clip_speed", "args": {"clip": main[6], "speed": 0.5}}], "speeds")
for cid in (main[1], main[4]):
    apply([{"tool": "add_effect", "args": {"clip": cid, "effect": "stylize.blur"}}], "effect")
for cid in main[:-1:2]:
    out, _ = c.tool("apply", {"ops": [{"tool": "add_transition", "args": {"clip": cid, "duration": 1.0}}]})
    if out.get("ok") is False:
        print("transition:", json.dumps(out)[:200])

# Titles.
apply([{"tool": "add_text", "args": {"text": f"Title {i + 1}", "at": 2.0 + i * 15.0}} for i in range(12)], "titles")

ok(c.tool("save_project", {"path": OUT}), "save")
import time; time.sleep(5)
info = ok(c.tool("inspect", {}), "inspect")
print(json.dumps({k: info.get(k) for k in ("path", "dirty", "dur", "clips", "fps", "w", "h")}))
print("tracks:", [(tk["i"], tk["type"], tk["clips"]) for tk in info["tracks"]])
