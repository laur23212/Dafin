"""Dafin reliability soak: random edits with checked invariants, the same sequence for a seed.

  python -I soak.py <project-in-C:\\perf\\projects> <label> [--ops 400] [--seed 1] [--exe PATH]

Starts an isolated Dafin on a copy (C:\\perf\\work), then for --ops steps picks a random op
(move, split, keyframe, add title, trim, duplicate, delete, seek, short play) and checks:

  undo/redo   after an edit, undo returns the exact pre-edit history hash and redo the post-edit
              one (every 5th edit, so the rest keep piling up history)
  round trip  every 60 ops: save-as to a scratch .drift, load it back, HEAD hash, clip count,
              duration and history total must match what was saved
  liveness    every MCP call answers within 30 s; the process stays alive
  log         new [critical]/[fatal] lines, ASSERT, and new crash-*.txt files are counted
  memory      private bytes sampled each second; slope over the run reported
  export      at the end, a 10 s export is re-imported: it must probe as ~10 s of video

Writes C:\\perf\\results\\<label>\\soak-<project>.md/.json and keeps the log slice.
"""
import sys, os, json, time, random, shutil, subprocess, glob, datetime
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dmcp
import bench  # sampler, log reader

args = sys.argv[1:]
OPS, SEED, EXE = 400, 1, r"C:\Program Files\Dafin\dafin.exe"
for flag in ("--ops", "--seed", "--exe"):
    if flag in args:
        i = args.index(flag); v = args[i + 1]; del args[i:i + 2]
        if flag == "--ops": OPS = int(v)
        elif flag == "--seed": SEED = int(v)
        else: EXE = v
PROJECT, LABEL = args[0], args[1]
if not PROJECT.endswith(".drift"):
    PROJECT += ".drift"
OUT = os.path.join(r"C:\perf\results", LABEL); os.makedirs(OUT, exist_ok=True)
WORK = os.path.join(r"C:\perf\work", f"soak-{LABEL}-{PROJECT}")
CRASH = os.path.join(os.environ["LOCALAPPDATA"], "Dafin", "crash")
rng = random.Random(SEED)
problems, counts = [], {}


def problem(kind, detail):
    problems.append({"t": round(time.time() - T0, 1), "kind": kind, "detail": str(detail)[:400]})
    print(f"  !! {kind}: {str(detail)[:200]}", flush=True)


def call(c, tool, a=None, timeout=30):
    t = time.perf_counter()
    try:
        out, ms = c.call("tools/call", {"name": tool, "arguments": a or {}}, timeout=timeout)
    except Exception as e:
        problem("no_answer", f"{tool}: {e}")
        return {"ok": False, "error": "no_answer"}
    if ms > 10000:
        problem("slow_call", f"{tool} {ms:.0f} ms")
    return out


def head(c):
    u = call(c, "inspect").get("undo", {})
    return u.get("hash"), u.get("depth")


def clips(c):
    info = call(c, "inspect", {"clips": True})
    rows = []
    for tk in info.get("tracks", []):
        for it in tk.get("items", []):
            rows.append({"id": it["id"], "start": it["start"], "dur": it["duration"], "kind": it.get("kind"),
                         "track": tk["i"], "type": tk["type"]})
    return info, rows


def random_edit(c, rows, dur):
    editable = [r for r in rows if r["type"] not in ("adjustment",)]
    if not editable:
        return None
    r = rng.choice(editable)
    k = rng.choice(["move", "move", "split", "keyframe", "keyframe", "title", "trim", "duplicate", "delete"])
    if k == "move":
        op = {"tool": "move_clip", "args": {"clip": r["id"], "at": round(max(0, r["start"] + rng.uniform(-2, 2)), 3)}}
    elif k == "split":
        if r["dur"] < 0.5:
            return None
        op = {"tool": "split_clip", "args": {"clip": r["id"], "at": round(r["start"] + r["dur"] * rng.uniform(0.2, 0.8), 3)}}
    elif k == "keyframe":
        prop = rng.choice(["opacity", "x", "y", "rotation"])
        val = {"opacity": rng.uniform(0.2, 1), "x": rng.uniform(0, 1500), "y": rng.uniform(0, 800), "rotation": rng.uniform(-30, 30)}[prop]
        op = {"tool": "set_keyframe", "args": {"clip": r["id"], "prop": prop, "at": round(r["start"] + r["dur"] * rng.random(), 3), "value": round(val, 3)}}
    elif k == "title":
        op = {"tool": "add_text", "args": {"text": f"soak {rng.randint(0, 9999)}", "at": round(rng.uniform(0, max(1, dur - 5)), 3)}}
    elif k == "trim":
        op = {"tool": "set_duration", "args": {"clip": r["id"], "duration": round(max(0.3, r["dur"] * rng.uniform(0.5, 1.0)), 3)}}
    elif k == "duplicate":
        op = {"tool": "duplicate_clip", "args": {"clip": r["id"]}}
    else:
        op = {"tool": "delete_clip", "args": {"clip": r["id"]}}
    return k, op


def log_problems(since):
    bad = []
    for t, ln in bench.read_log_lines(since):
        low = ln.lower()
        if "[critical]" in low or "[fatal]" in low or "assert" in low:
            bad.append(ln)
    return bad


def main():
    global T0
    if not bench.no_dafin_running():
        raise SystemExit("another dafin.exe is running: close it first")
    shutil.copy2(os.path.join(r"C:\perf\projects", PROJECT), WORK)
    os.chmod(WORK, 0o666)
    crashes_before = set(glob.glob(os.path.join(CRASH, "crash-*.txt")))
    env = dict(os.environ, DRIFT_PERF_LOG="1", QT_FORCE_STDERR_LOGGING="1")
    T0 = time.time()
    proc = subprocess.Popen([EXE, "--agent-access", "--isolated-session", WORK], env=env,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    sampler = bench.Sampler(proc.pid); sampler.start()
    c = None
    while time.time() - T0 < 180:
        try:
            rec = dmcp.find_instance(proc.pid)
            if not rec.get("loading") and rec.get("project"):
                c = dmcp.Client(proc.pid)
                if call(c, "inspect").get("path"):
                    break
        except (SystemExit, Exception):
            pass
        time.sleep(0.3)
    else:
        raise SystemExit("project did not open")
    info, rows = clips(c)
    dur = float(info["dur"])
    edits = 0
    for step in range(1, OPS + 1):
        if proc.poll() is not None:
            problem("process_exit", f"exit code {proc.returncode} at step {step}")
            break
        roll = rng.random()
        if roll < 0.08:
            call(c, "seek", {"at": round(rng.uniform(0, dur), 3)}); counts["seek"] = counts.get("seek", 0) + 1
        elif roll < 0.11:
            call(c, "play"); time.sleep(rng.uniform(0.3, 1.5)); call(c, "pause"); counts["play"] = counts.get("play", 0) + 1
        else:
            pick = random_edit(c, rows, dur)
            if not pick:
                continue
            kind, op = pick
            check = (edits % 5 == 0)
            before = head(c)[0] if check else None
            out = call(c, "apply", {"ops": [op]})
            counts[kind] = counts.get(kind, 0) + 1
            if out.get("ok") is False:
                counts["rejected"] = counts.get("rejected", 0) + 1  # snapping / bad range: fine, not a bug
                if out.get("error") == "no_answer":
                    break
            else:
                edits += 1
                if check:
                    after = head(c)[0]
                    u = call(c, "undo")
                    if head(c)[0] != before:
                        problem("undo_mismatch", f"{kind}: before {before}, after undo {head(c)[0]} ({u})")
                    call(c, "redo")
                    if head(c)[0] != after:
                        problem("redo_mismatch", f"{kind}: after {after}, after redo {head(c)[0]}")
                    counts["undo_redo_checked"] = counts.get("undo_redo_checked", 0) + 1
            if step % 10 == 0:
                info, rows = clips(c)
                dur = float(info.get("dur") or dur)
        if step % 60 == 0:
            info, rows = clips(c)
            h, _ = head(c)
            hist = call(c, "list_history", {"limit": 1}).get("total")
            savep = os.path.join(r"C:\perf\work", f"soak-{LABEL}-rt{step}.drift")
            call(c, "save_project", {"path": savep, "saveAs": True}, timeout=600)
            call(c, "load_project", {"path": savep}, timeout=300)
            info2, rows2 = clips(c)
            h2, _ = head(c)
            hist2 = call(c, "list_history", {"limit": 1}).get("total")
            same = (h == h2, len(rows) == len(rows2), abs(float(info["dur"]) - float(info2["dur"])) < 0.01, hist == hist2)
            if not all(same):
                problem("round_trip", f"step {step}: hash {h}->{h2}, clips {len(rows)}->{len(rows2)}, "
                                      f"dur {info['dur']}->{info2['dur']}, history {hist}->{hist2}")
            counts["round_trips"] = counts.get("round_trips", 0) + 1
            print(f"[{LABEL}] step {step}/{OPS}: {len(rows2)} clips, history {hist2}, problems {len(problems)}", flush=True)
            rows = rows2
    # Export validity.
    export_ok = None
    if proc.poll() is None:
        call(c, "set_work_area", {"in": 0, "out": min(10.0, dur)})
        outp = os.path.join(r"C:\perf\work", f"soak-{LABEL}-export.mp4")
        if os.path.exists(outp):
            os.remove(outp)
        ex = call(c, "export_video", {"path": outp, "video": "h264", "height": 720, "crf": 23, "work_area": True, "audio": "aac"})
        e0 = time.time()
        while time.time() - e0 < 600:
            st = call(c, "export_status")
            if not (st.get("busy") or st.get("active")) and time.time() - e0 > 2:
                break
            time.sleep(1)
        path = ex.get("path") or outp
        if os.path.exists(path) and os.path.getsize(path) > 1000:
            call(c, "import_media", {"paths": [path]}, timeout=60)
            got = [a for a in call(c, "list_assets").get("assets", []) if a["name"] == os.path.basename(path)]
            d = float(got[0].get("dur") or 0) if got else 0
            export_ok = abs(d - min(10.0, dur)) < 0.5
            if not export_ok:
                problem("export_invalid", f"probed {d} s, expected {min(10.0, dur)}")
        else:
            export_ok = False
            problem("export_missing", f"{path}: {st}")
        call(c, "quit_instance", {"discard": True})
    try:
        proc.wait(60)
    except Exception:
        proc.kill(); problem("quit_hang", "did not exit within 60 s")
    sampler.stop = True
    time.sleep(1.5)
    new_crashes = sorted(set(glob.glob(os.path.join(CRASH, "crash-*.txt"))) - crashes_before)
    for f in new_crashes:
        problem("crash_report", f)
    bad_log = log_problems(T0)
    for ln in bad_log[:20]:
        problem("log", ln)
    s = sampler.rows
    slope = None
    if len(s) > 60:
        n = len(s); xs = [r[0] - s[0][0] for r in s]; ys = [r[3] for r in s]
        mx, my = sum(xs) / n, sum(ys) / n
        slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / max(1e-9, sum((x - mx) ** 2 for x in xs)) * 60
    res = {"label": LABEL, "project": PROJECT, "seed": SEED, "ops": OPS, "exe": EXE,
           "date": datetime.datetime.now().isoformat(timespec="seconds"), "wall_s": round(time.time() - T0),
           "counts": counts, "export_ok": export_ok, "problems": problems, "crash_reports": new_crashes,
           "private_mb_start": round(s[0][3]) if s else None, "private_mb_end": round(s[-1][3]) if s else None,
           "private_mb_peak": round(max(r[3] for r in s)) if s else None,
           "private_mb_per_min": round(slope, 1) if slope is not None else None}
    base = os.path.join(OUT, "soak-" + PROJECT.replace(".drift", ""))
    json.dump(res, open(base + ".json", "w"), indent=1)
    with open(base + "-log.txt", "w", encoding="utf-8") as fh:
        fh.write("\n".join(l for _, l in bench.read_log_lines(T0)))
    L = [f"# Soak {LABEL} / {PROJECT} (seed {SEED}, {OPS} ops, {res['wall_s']} s)", "",
         f"- ops: {json.dumps(counts)}", f"- export re-imported OK: {export_ok}",
         f"- private MB start/peak/end: {res['private_mb_start']} / {res['private_mb_peak']} / {res['private_mb_end']}, "
         f"trend {res['private_mb_per_min']} MB/min", f"- problems: {len(problems)}", ""]
    L += [f"- `{p['kind']}` at {p['t']} s: {p['detail']}" for p in problems]
    open(base + ".md", "w", encoding="utf-8").write("\n".join(L) + "\n")
    print("\n".join(L))


if __name__ == "__main__":
    main()
