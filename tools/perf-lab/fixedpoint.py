# Save -> reopen twice with no edits: is the history HEAD hash a fixed point after the first load?
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dmcp, bench
EXE = r"C:\Program Files\Dafin\dafin.exe"
src = sys.argv[1]
d = os.path.dirname(src)
assert bench.no_dafin_running()
proc = subprocess.Popen([EXE, "--agent-access", "--isolated-session", src], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
t0 = time.time(); c = None
while time.time() - t0 < 180:
    try:
        rec = dmcp.find_instance(proc.pid)
        if not rec.get("loading") and rec.get("project"):
            c = dmcp.Client(proc.pid)
            if c.tool("inspect")[0].get("path"): break
    except (SystemExit, Exception): pass
    time.sleep(0.3)
def head():
    u = c.tool("inspect")[0].get("undo", {}); return u.get("hash"), u.get("depth")
out = [("loaded a", head())]
print(out[-1], flush=True)
for name in ("b", "c", "d"):
    p = os.path.join(d, name + ".drift")
    c.tool("save_project", {"path": p, "saveAs": True})
    out.append((f"saved {name}", head()))
    c.call("tools/call", {"name": "load_project", "arguments": {"path": p}})
    while os.path.normcase(c.tool("inspect")[0].get("path", "")) != os.path.normcase(p): time.sleep(0.3)
    out.append((f"loaded {name}", head())); print(out[-2:], os.path.getsize(p), flush=True)
for k, v in out: print(k, v)
try: c.tool("quit_instance", {"mode": "discard"})
except Exception: pass
time.sleep(3); proc.kill() if proc.poll() is None else None
