"""Minimal Dafin MCP client for the perf lab.

Finds an instance in the session registry (~/drift/mcp-sessions/<pid>.json), talks
JSON-RPC over HTTP, and times every call. Usage as a CLI:
  python dmcp.py [--pid N] <tool> '<json args>'
"""
import json, os, sys, time, glob, urllib.request

REG = os.path.join(os.path.expanduser("~"), "drift", "mcp-sessions")


def alive(pid):
    import ctypes
    h = ctypes.windll.kernel32.OpenProcess(0x1000, False, int(pid))
    if not h:
        return False
    code = ctypes.c_ulong()
    ctypes.windll.kernel32.GetExitCodeProcess(h, ctypes.byref(code))
    ctypes.windll.kernel32.CloseHandle(h)
    return code.value == 259


def find_instance(pid=None):
    recs = []
    for f in glob.glob(os.path.join(REG, "*.json")):
        try:
            r = json.load(open(f, encoding="utf-8"))
        except Exception:
            continue
        if alive(r.get("pid", 0)):
            recs.append(r)
    if pid:
        recs = [r for r in recs if int(r["pid"]) == int(pid)]
    else:
        recs = [r for r in recs if r.get("isolated")]
    if len(recs) != 1:
        raise SystemExit(f"need exactly one isolated live instance, found {[(r['pid'], r.get('isolated')) for r in recs]}")
    return recs[0]


class Client:
    def __init__(self, pid=None):
        r = find_instance(pid)
        if not r.get("isolated"):
            raise SystemExit("refusing: instance is not isolated (user's own editor?)")
        self.pid = int(r["pid"])
        self.url = f"http://127.0.0.1:{r['port']}/mcp"
        self.token = r["token"]
        self.n = 0
        self.call("initialize", {"protocolVersion": "2025-03-26", "capabilities": {},
                                 "clientInfo": {"name": "perf-lab", "version": "1"}}, raw=True)

    def call(self, method, params, raw=False, timeout=600):
        self.n += 1
        body = json.dumps({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params}).encode()
        req = urllib.request.Request(self.url, body, {
            "Authorization": f"Bearer {self.token}", "Content-Type": "application/json",
            "Accept": "application/json, text/event-stream"})
        t = time.perf_counter()
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            data = resp.read().decode("utf-8")
        ms = (time.perf_counter() - t) * 1000
        if data.startswith("event:") or data.startswith("data:"):
            data = "".join(l[5:] for l in data.splitlines() if l.startswith("data:"))
        msg = json.loads(data)
        return (msg, ms) if raw else self._unwrap(msg, ms)

    @staticmethod
    def _unwrap(msg, ms):
        if "error" in msg:
            return {"ok": False, "rpc_error": msg["error"]}, ms
        res = msg.get("result", {})
        texts = [c.get("text", "") for c in res.get("content", []) if c.get("type") == "text"]
        out = None
        if texts:
            try:
                out = json.loads(texts[0])
            except Exception:
                out = {"text": "\n".join(texts)}
        else:
            out = res
        if res.get("isError") and isinstance(out, dict):
            out.setdefault("ok", False)
        return out, ms

    def tool(self, name, args=None):
        return self.call("tools/call", {"name": name, "arguments": args or {}})


if __name__ == "__main__":
    a = sys.argv[1:]
    pid = None
    if a and a[0] == "--pid":
        pid, a = a[1], a[2:]
    c = Client(pid)
    out, ms = c.tool(a[0], json.loads(a[1]) if len(a) > 1 else {})
    print(json.dumps(out, indent=1, ensure_ascii=False)[:20000])
    print(f"[{ms:.1f} ms]", file=sys.stderr)
