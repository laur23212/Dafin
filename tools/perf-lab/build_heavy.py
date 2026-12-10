"""media-heavy.drift = media-real + the first long video in D:\\perf\\media on its own video track (under the
main track, full timeline length) + 6 WAVs on 6 audio tracks (the earlier worst case had 6 audio layers)."""
import sys, json, os, time, glob
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dmcp import Client
c = Client()
def ok(res, what):
    out, ms = res
    if not (isinstance(out, dict) and out.get("ok", True) is not False):
        raise SystemExit(f"{what} failed: {json.dumps(out)[:800]}")
    return out
ok(c.tool("load_project", {"path": r"C:\perf\projects\media-real.drift"}), "load")
info = ok(c.tool("inspect", {}), "inspect"); dur = float(info["dur"])
paths = sorted(glob.glob(r"D:\perf\media\*.mp4"))[:1] + sorted(glob.glob(r"D:\perf\media\*.wav"))[:6]
ok(c.tool("import_media", {"paths": paths}), "import")
assets = {a["name"].lower(): a for a in ok(c.tool("list_assets", {}), "assets")["assets"]}
for p in paths:
    a = assets[os.path.basename(p).lower()]; print(a)
n_tracks = len(info["tracks"])
vid = assets[os.path.basename(paths[0]).lower()]
r = ok(c.tool("place_clip", {"asset": vid["id"], "at": 0, "new_track": True, "track": n_tracks}), "place video")
print("video:", r)
ok(c.tool("set_duration", {"clip": r["id"], "duration": dur}), "trim video")
for p in paths[1:]:
    a = assets[os.path.basename(p).lower()]
    ok(c.tool("add_track", {"type": "audio"}), "audio track")
    info = ok(c.tool("inspect", {}), "inspect")
    at = [t["i"] for t in info["tracks"] if t["type"] == "audio" and t["clips"] == 0][0]
    r = ok(c.tool("place_clip", {"asset": a["id"], "at": 0, "track": at}), "place audio")
    ok(c.tool("set_duration", {"clip": r["id"], "duration": dur}), "trim audio")
ok(c.tool("save_project", {"path": r"C:\perf\projects\media-heavy.drift", "saveAs": True}), "save")
time.sleep(5)
info = ok(c.tool("inspect", {}), "inspect")
print(json.dumps({k: info.get(k) for k in ("path", "dirty", "dur", "clips")}))
print([(t["i"], t["type"], t["clips"]) for t in info["tracks"]])
