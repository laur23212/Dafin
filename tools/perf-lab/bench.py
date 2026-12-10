"""Dafin perf benchmark: the same scripted session every run.

  python -I bench.py <project-name-in-C:\\perf\\projects> <label> [--exe PATH]

Copies the project into C:\\perf\\work, starts an isolated Dafin with the timing switches,
drives it over MCP (HTTP, straight to the instance), samples memory/CPU every second, cuts
each scenario's slice out of dafin.log, and writes C:\\perf\\results\\<label>\\ :
  summary.md / summary.json   per-scenario table (median p95, worst max, over33, n per step)
  resources.csv               1 s samples: working set, private bytes, CPU seconds
  rtt.csv                     every MCP call: scenario, tool, ms
  log-<scenario>.txt          raw log slice

Scenarios (handoff section 3): S1 open, S2 60 seeks, S3 20 s play, S4 30 edits + 30 undo,
S5 = (S2,S3,S4) x3, S6 60 s 1080p export, S7 save after 120 extra edits (so history is deep).
"""
import sys, os, json, time, shutil, subprocess, threading, ctypes, re, glob, statistics, datetime
from ctypes import wintypes
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dmcp

EXE = r"C:\Program Files\Dafin\dafin.exe"
LOGDIR = os.path.join(os.environ["LOCALAPPDATA"], "Dafin", "Dafin", "logs")
GAP = 3.0

PROJECT = LABEL = SRC = WORK = OUT = None


def parse_args():
    global EXE, PROJECT, LABEL, SRC, WORK, OUT
    args = sys.argv[1:]
    if "--exe" in args:
        i = args.index("--exe"); EXE = args[i + 1]; del args[i:i + 2]
    PROJECT, LABEL = args[0], args[1]
    SRC = os.path.join(r"C:\perf\projects", PROJECT)
    WORK = os.path.join(r"C:\perf\work", f"{LABEL}-{PROJECT}")
    OUT = os.path.join(r"C:\perf\results", LABEL)
    os.makedirs(OUT, exist_ok=True)

# ---------------------------------------------------------------- process sampling (ctypes)
k32 = ctypes.windll.kernel32
psapi = ctypes.windll.psapi


class PMC(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD),
                ("PeakWorkingSetSize", ctypes.c_size_t), ("WorkingSetSize", ctypes.c_size_t),
                ("QuotaPeakPagedPoolUsage", ctypes.c_size_t), ("QuotaPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t), ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                ("PagefileUsage", ctypes.c_size_t), ("PeakPagefileUsage", ctypes.c_size_t),
                ("PrivateUsage", ctypes.c_size_t)]


def proc_sample(h):
    pmc = PMC(); pmc.cb = ctypes.sizeof(PMC)
    psapi.GetProcessMemoryInfo(h, ctypes.byref(pmc), pmc.cb)
    c, e, kt, ut = wintypes.FILETIME(), wintypes.FILETIME(), wintypes.FILETIME(), wintypes.FILETIME()
    k32.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(kt), ctypes.byref(ut))
    ft = lambda f: ((f.dwHighDateTime << 32) | f.dwLowDateTime) / 1e7
    return pmc.WorkingSetSize / 2**20, pmc.PrivateUsage / 2**20, ft(kt) + ft(ut)


class Sampler(threading.Thread):
    def __init__(self, pid):
        super().__init__(daemon=True)
        self.h = k32.OpenProcess(0x1000 | 0x0010, False, pid)  # QUERY_LIMITED | VM_READ
        self.rows, self.scenario, self.stop = [], "S1", False

    def run(self):
        while not self.stop:
            try:
                ws, priv, cpu = proc_sample(self.h)
                self.rows.append((time.time(), self.scenario, ws, priv, cpu))
            except Exception:
                pass
            time.sleep(1.0)


# ---------------------------------------------------------------- helpers
rtt = []
current = {"s": "S1"}
marks = []  # (scenario, start_epoch, end_epoch)


def call(c, tool, a=None):
    out, ms = c.tool(tool, a or {})
    rtt.append((current["s"], tool if tool != "apply" else "apply:" + a["ops"][0]["tool"], round(ms, 1),
                bool(isinstance(out, dict) and out.get("ok", True) is not False)))
    return out


class scenario:
    def __init__(self, name, sampler):
        self.name, self.sampler = name, sampler

    def __enter__(self):
        current["s"] = self.name; self.sampler.scenario = self.name
        self.t0 = time.time(); print(f"[{LABEL}] {self.name} ...", flush=True)
        return self

    def __exit__(self, *a):
        t1 = time.time(); marks.append((self.name, self.t0, t1))
        print(f"[{LABEL}] {self.name} {t1 - self.t0:.1f}s", flush=True)
        time.sleep(GAP)


def no_dafin_running():
    r = subprocess.run(["tasklist", "/FI", "IMAGENAME eq dafin.exe", "/NH"], capture_output=True, text=True)
    return "dafin.exe" not in r.stdout.lower()


# ---------------------------------------------------------------- scenarios
def s2_seeks(c, dur):
    for i in range(60):
        call(c, "seek", {"at": round(((i * 0.6180339887) % 1.0) * dur * 0.98, 3)})
        time.sleep(0.25)
    time.sleep(2.0)


def s3_play(c):
    call(c, "seek", {"at": 0}); call(c, "play"); time.sleep(20.0); call(c, "pause"); time.sleep(1.0)


def edit_candidates(c):
    """Non-text clips with >= 1.2 s free after them on their track, middle of the timeline first."""
    info = call(c, "inspect", {"clips": True})
    cands = []
    for tk in info["tracks"]:
        items = sorted(tk.get("items", []), key=lambda x: x["start"])
        for a, b in zip(items, items[1:] + [None]):
            if a.get("kind") in ("text", "subtitle", "adjustment") or tk["type"] in ("adjustment", "audio"):
                continue
            gap = (b["start"] if b else 1e9) - (a["start"] + a["duration"])
            if gap >= 1.2 and a["duration"] >= 3.0:
                cands.append({"id": a["id"], "start": a["start"], "dur": a["duration"]})
    mid = info["dur"] / 2
    cands.sort(key=lambda x: abs(x["start"] - mid))
    return cands[:8], info["dur"]


def s4_edits(c, cands, dur):
    n_ok = 0
    for i in range(30):
        cl = cands[i % len(cands)]
        kind = i % 4
        if kind == 0:
            op = {"tool": "move_clip", "args": {"clip": cl["id"], "at": round(cl["start"] + 0.2, 3)}}
        elif kind == 1:
            op = {"tool": "set_keyframe", "args": {"clip": cl["id"], "prop": "opacity",
                                                     "at": round(cl["start"] + 0.5, 3), "value": 0.8}}
        elif kind == 2:
            op = {"tool": "split_clip", "args": {"clip": cl["id"], "at": round(cl["start"] + cl["dur"] * 0.75, 3)}}
        else:
            op = {"tool": "add_text", "args": {"text": f"bench {i}", "at": round((i * 0.37 % 1.0) * dur * 0.9, 3)}}
        out = call(c, "apply", {"ops": [op]})
        if out.get("ok") is not False:
            n_ok += 1
            if kind == 0:
                r = out["done"][0]["result"]
                cl["start"] = float(r.get("placed", r.get("start", cl["start"] + 0.2)))
            elif kind == 2:
                cl["dur"] = cl["dur"] * 0.75
        else:
            print("   edit failed:", json.dumps(out)[:200])
        time.sleep(0.5)
    for i in range(n_ok):
        call(c, "undo"); time.sleep(0.5)
    return n_ok


# ---------------------------------------------------------------- log parsing
PERF = re.compile(r"^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+) \[\w+\] DafinPerf (\S+) n=(\d+) p50=([\d.]+) p95=([\d.]+) "
                  r"max=([\d.]+) sum=([\d.]+) over16=(\d+) over33=(\d+)")
TS = re.compile(r"^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+) ")


def read_log_lines(since):
    files = sorted(glob.glob(os.path.join(LOGDIR, "dafin.log*")), key=os.path.getmtime)
    lines = []
    for f in files:
        if os.path.getmtime(f) < since - 5:
            continue
        with open(f, encoding="utf-8", errors="replace") as fh:
            for ln in fh:
                m = TS.match(ln)
                if m:
                    t = datetime.datetime.strptime(m.group(1), "%Y-%m-%d %H:%M:%S.%f").timestamp()
                    if t >= since - 1:
                        lines.append((t, ln.rstrip("\n")))
    lines.sort(key=lambda x: x[0])
    return lines


def summarize(lines, t0, t1):
    steps, other = {}, []
    for t, ln in lines:
        if not (t0 <= t <= t1 + 1.2):  # the summary of the last second lands just after the end
            continue
        m = PERF.match(ln)
        if m:
            s = steps.setdefault(m.group(2), {"n": 0, "p95": [], "max": 0.0, "sum": 0.0, "over16": 0, "over33": 0})
            s["n"] += int(m.group(3)); s["p95"].append(float(m.group(5)))
            s["max"] = max(s["max"], float(m.group(6))); s["sum"] += float(m.group(7))
            s["over16"] += int(m.group(8)); s["over33"] += int(m.group(9))
        elif "DafinPerf" not in ln and ("playback" in ln.lower() or "stats" in ln.lower()):
            other.append(ln)
    for s in steps.values():
        s["p95_median"] = round(statistics.median(s["p95"]), 2); del s["p95"]
        s["sum"] = round(s["sum"], 1)
    return steps, other


# ---------------------------------------------------------------- main
def main():
    if not no_dafin_running():
        raise SystemExit("another dafin.exe is running: close it first (shared logs disturb timings)")
    shutil.copy2(SRC, WORK)
    os.chmod(WORK, 0o666)
    env = dict(os.environ, DRIFT_PERF_LOG="1", DRIFT_PLAYBACK_STATS="1", QT_FORCE_STDERR_LOGGING="1")
    run_t0 = time.time()
    proc = subprocess.Popen([EXE, "--agent-access", "--isolated-session", WORK], env=env,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    sampler = Sampler(proc.pid); sampler.start()
    current["s"] = "S1"
    # S1: until the registry says the project finished loading and inspect answers with it.
    c = None
    s1_t0 = time.time()
    while time.time() - s1_t0 < 180:
        try:
            rec = dmcp.find_instance(proc.pid)
            if not rec.get("loading") and rec.get("project"):
                c = dmcp.Client(proc.pid)
                info = call(c, "inspect")
                if info.get("path") and os.path.normcase(os.path.abspath(info["path"])) == os.path.normcase(WORK):
                    break
        except SystemExit:
            pass
        except Exception:
            pass
        time.sleep(0.2)
    else:
        raise SystemExit("S1: project did not open within 180 s")
    open_s = time.time() - s1_t0
    print(f"[{LABEL}] S1 open {open_s:.1f}s; idling 15 s", flush=True)
    time.sleep(15.0)
    marks.append(("S1", s1_t0, time.time()))
    time.sleep(GAP)
    dur = float(info["dur"])

    with scenario("S2", sampler):
        s2_seeks(c, dur)
    with scenario("S3", sampler):
        s3_play(c)
    with scenario("S4", sampler):
        cands, _ = edit_candidates(c)
        s4_edits(c, cands, dur)
    for r in range(3):
        with scenario(f"S5.{r + 1}-seeks", sampler):
            s2_seeks(c, dur)
        with scenario(f"S5.{r + 1}-play", sampler):
            s3_play(c)
        with scenario(f"S5.{r + 1}-edits", sampler):
            cands, _ = edit_candidates(c)
            s4_edits(c, cands, dur)
    with scenario("S5-idle", sampler):
        time.sleep(30.0)
    with scenario("S6", sampler):
        call(c, "set_work_area", {"in": 0, "out": min(60.0, dur)})
        outp = os.path.join(r"C:\perf\work", f"{LABEL}-{PROJECT}-export.mp4")
        if os.path.exists(outp):
            os.remove(outp)
        ex = call(c, "export_video", {"path": outp, "video": "h264", "height": 1080, "crf": 20,
                                       "fps": 0, "work_area": True, "audio": "aac"})
        print("   export:", json.dumps(ex)[:200])
        e0 = time.time(); busy_seen = False
        while time.time() - e0 < 900:
            st = call(c, "export_status")
            busy = st.get("busy") or st.get("active")
            busy_seen = busy_seen or busy
            if not busy and (busy_seen or time.time() - e0 > 5):
                break
            time.sleep(1.0)
        export_s = time.time() - e0
        export_msg = st.get("message")
    with scenario("S7-prep", sampler):
        cands, _ = edit_candidates(c)
        for i in range(120):
            cl = cands[i % len(cands)]
            call(c, "apply", {"ops": [{"tool": "set_keyframe", "args": {
                "clip": cl["id"], "prop": "opacity", "at": round(cl["start"] + 0.1 + (i // len(cands)) * 0.1, 3),
                "value": 0.5 + (i % 5) * 0.1}}]})
    with scenario("S7", sampler):
        hist = call(c, "list_history", {"limit": 1})
        savep = os.path.join(r"C:\perf\work", f"{LABEL}-{PROJECT}-saved.drift")
        s0 = time.time()
        call(c, "save_project", {"path": savep, "saveAs": True})
        while time.time() - s0 < 300:
            info = call(c, "inspect")
            if not info.get("dirty") and info.get("path") and \
                    os.path.normcase(os.path.abspath(info["path"])) == os.path.normcase(savep):
                break
            time.sleep(0.1)
        save_s = time.time() - s0
        save_mb = os.path.getsize(savep) / 2**20 if os.path.exists(savep) else None

    current["s"] = "quit"
    try:
        call(c, "quit_instance", {"discard": True})
    except Exception:
        pass
    try:
        proc.wait(60)
    except Exception:
        proc.kill()
    sampler.stop = True
    time.sleep(1.5)

    # ------------------------------------------------------------ write results
    lines = read_log_lines(run_t0)
    res = {"label": LABEL, "project": PROJECT, "exe": EXE, "date": datetime.datetime.now().isoformat(timespec="seconds"),
           "open_s": round(open_s, 2), "export_s": round(export_s, 1), "export_msg": export_msg,
           "save_s": round(save_s, 2), "save_mb": save_mb and round(save_mb, 1),
           "history_total": hist.get("total"), "resources_line": next((l for _, l in lines if "Resources:" in l), None),
           "perf_enabled": any("DafinPerf enabled" in l for _, l in lines), "scenarios": {}}
    for name, t0, t1 in marks:
        steps, other = summarize(lines, t0, t1)
        smp = [r for r in sampler.rows if t0 <= r[0] <= t1]
        calls = [r[2] for r in rtt if r[0] == name]
        res["scenarios"][name] = {
            "wall_s": round(t1 - t0, 1), "steps": steps, "playback": other[-3:],
            "peak_ws_mb": round(max((r[2] for r in smp), default=0)), "peak_private_mb": round(max((r[3] for r in smp), default=0)),
            "end_private_mb": round(smp[-1][3]) if smp else None,
            "cpu_s": round(smp[-1][4] - smp[0][4], 1) if len(smp) > 1 else None,
            "mcp_calls": len(calls), "mcp_ms_median": round(statistics.median(calls), 1) if calls else None,
            "mcp_ms_max": round(max(calls), 1) if calls else None,
            "mcp_failed": sum(1 for r in rtt if r[0] == name and not r[3])}
        with open(os.path.join(OUT, f"log-{PROJECT}-{name}.txt"), "w", encoding="utf-8") as fh:
            fh.write("\n".join(l for t, l in lines if t0 - 0.5 <= t <= t1 + 1.2))
    base = os.path.join(OUT, PROJECT.replace(".drift", ""))
    json.dump(res, open(base + "-summary.json", "w"), indent=1)
    with open(base + "-resources.csv", "w") as fh:
        fh.write("epoch,scenario,working_mb,private_mb,cpu_s\n")
        for r in sampler.rows:
            fh.write(f"{r[0]:.1f},{r[1]},{r[2]:.0f},{r[3]:.0f},{r[4]:.2f}\n")
    with open(base + "-rtt.csv", "w") as fh:
        fh.write("scenario,tool,ms,ok\n")
        for r in rtt:
            fh.write(",".join(map(str, r)) + "\n")
    write_md(res, base + "-summary.md")
    print(open(base + "-summary.md", encoding="utf-8").read())


KEY = ["seek.gui", "seek.engine", "seek.emit", "composite.work", "composite.work.approx", "decode.wait",
       "frame.latency.seek", "frame.readback", "frame.arrive", "snapshot.copy", "edit.push", "edit.finish",
       "edit.tracks", "gui.stall"]


def write_md(res, path):
    L = [f"# {res['label']} / {res['project']}", "",
         f"- exe: `{res['exe']}`, {res['date']}, perf log on: {res['perf_enabled']}",
         f"- {res['resources_line'] and res['resources_line'].split('Resources: ')[-1]}",
         f"- S1 open {res['open_s']} s; S6 export (60 s, 1080p h264) {res['export_s']} s ({res['export_msg']}); "
         f"S7 save {res['save_s']} s, {res['save_mb']} MB, history {res['history_total']} states", "",
         "| scenario | wall s | peak WS MB | peak priv MB | end priv MB | CPU s | MCP calls | MCP med/max ms | failed |",
         "|---|---|---|---|---|---|---|---|---|"]
    for n, s in res["scenarios"].items():
        L.append(f"| {n} | {s['wall_s']} | {s['peak_ws_mb']} | {s['peak_private_mb']} | {s['end_private_mb']} | {s['cpu_s']} | "
                 f"{s['mcp_calls']} | {s['mcp_ms_median']}/{s['mcp_ms_max']} | {s['mcp_failed']} |")
    L += ["", "Per step (ms): median of the per-second p95 / worst max / over33 total / n", ""]
    names = list(res["scenarios"])
    L.append("| step | " + " | ".join(names) + " |")
    L.append("|---|" + "---|" * len(names))
    allsteps = sorted({k for s in res["scenarios"].values() for k in s["steps"]}, key=lambda k: (k not in KEY, KEY.index(k) if k in KEY else 0, k))
    for k in allsteps:
        row = []
        for n in names:
            st = res["scenarios"][n]["steps"].get(k)
            row.append(f"{st['p95_median']}/{st['max']:.0f}/{st['over33']}/{st['n']}" if st else "")
        L.append(f"| {k} | " + " | ".join(row) + " |")
    pb = [(n, s["playback"]) for n, s in res["scenarios"].items() if s["playback"]]
    if pb:
        L += ["", "Playback lines:", ""] + [f"- {n}: `{l.split('] ', 1)[-1][:220]}`" for n, ls in pb for l in ls]
    open(path, "w", encoding="utf-8").write("\n".join(L) + "\n")


if __name__ == "__main__":
    parse_args()
    main()
