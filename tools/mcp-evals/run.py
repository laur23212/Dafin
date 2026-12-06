#!/usr/bin/env python3
"""Editing evals over MCP: build a task's project, let an agent work on it, measure the result.

The agent part is yours: run `setup`, paste the printed prompt into the agent you are testing
(Claude Code, Codex, Dafin's own Agent panel), then run `check`. The checks read Dafin's own
reports (edit_report, verify_export), so two runs (before and after a skill change, or two
models) can be compared with `compare`.

    python3 run.py setup messy-short --url http://127.0.0.1:4731/mcp --token <key>
    python3 run.py check messy-short --url ... --token ... --out results/run-a.json
    python3 run.py compare results/run-a.json results/run-b.json

--url/--token come from Settings > AI > Agent access (Copy setup), or from the banner of
`drift --headless --mcp-port 4731`. Python standard library only. setup replaces the open
project with a new one; save your work first.
"""
import argparse
import json
import math
import os
import struct
import sys
import tempfile
import time
import urllib.request
import wave
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))


# ----------------------------------------------------------------------------- MCP client

class Mcp:
    def __init__(self, url, token):
        self.url = url
        self.token = token
        self.seq = 0

    def call(self, name, args=None):
        self.seq += 1
        body = json.dumps({"jsonrpc": "2.0", "id": self.seq, "method": "tools/call",
                           "params": {"name": name, "arguments": args or {}}}).encode()
        req = urllib.request.Request(self.url, data=body, method="POST", headers={
            "Content-Type": "application/json", "Accept": "application/json",
            "Authorization": "Bearer " + self.token})
        with urllib.request.urlopen(req, timeout=600) as resp:
            reply = json.loads(resp.read().decode())
        if "error" in reply:
            raise RuntimeError(f"{name}: {reply['error']}")
        result = reply["result"]
        for item in result.get("content", []):
            if item.get("type") == "text":
                return json.loads(item["text"])
        return result

    def must(self, name, args=None):
        out = self.call(name, args)
        if not out.get("ok", True):
            raise RuntimeError(f"{name} failed: {json.dumps(out)[:400]}")
        return out


# ----------------------------------------------------------------------------- media

def write_png(path, rgb, w=320, h=568):
    row = b"\x00" + bytes(rgb) * w
    raw = row * h
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def write_wav(path, seconds, hz, amplitude, rate=48000):
    frames = int(seconds * rate)
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(rate)
        data = bytearray()
        for i in range(frames):
            v = int(max(-1.0, min(1.0, amplitude * math.sin(2 * math.pi * hz * i / rate))) * 32767)
            data += struct.pack("<hh", v, v)
        w.writeframes(bytes(data))


def make_media(task, folder):
    paths = {}
    for m in task.get("media", []):
        p = os.path.join(folder, m["name"])
        if m["kind"] == "png":
            write_png(p, m["color"])
        elif m["kind"] == "wav":
            write_wav(p, m["seconds"], m["hz"], m["amplitude"])
        paths[m["name"]] = p
    return paths


# ----------------------------------------------------------------------------- tasks

def load_task(name):
    path = name if name.endswith(".json") else os.path.join(HERE, "tasks", name + ".json")
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def setup(mcp, task, user_media):
    folder = tempfile.mkdtemp(prefix="dafin-eval-" + task["id"] + "-")
    paths = make_media(task, folder)
    if task.get("user_media"):
        if not user_media:
            sys.exit(f"{task['id']} needs --media <your recording>")
        paths["$user"] = os.path.abspath(user_media)
    mcp.must("new_project", {})
    if task.get("canvas"):
        w, h = task["canvas"]
        mcp.must("set_project_setup", {"width": w, "height": h, "fps": task.get("fps", 30)})
    imported = mcp.must("import_media", {"paths": list(paths.values())})
    ids = {}
    for name, path in paths.items():
        for a in imported.get("assets", []):
            if os.path.basename(path) == a.get("name") or a.get("path") == path:
                ids[name] = a["id"]
    if len(ids) < len(paths):
        listed = mcp.must("list_assets", {}).get("assets", [])
        for name, path in paths.items():
            for a in listed:
                if name not in ids and os.path.basename(path) == a.get("name"):
                    ids[name] = a["id"]
    for item in task["timeline"]:
        if "text" in item:
            ops = [{"tool": "add_text", "args": {"text": item["text"], "at": item["at"]}},
                   {"tool": "set_duration", "args": {"clip": {"$ref": "0.id"}, "duration": item["duration"]}}]
            if "box" in item:
                x, y, w, h = item["box"]
                ops.append({"tool": "set_transform", "args": {"clip": {"$ref": "0.id"}, "x": x, "y": y, "w": w, "h": h}})
            mcp.must("apply", {"ops": ops})
            continue
        ops = [{"tool": "place_clip", "args": {"asset": ids[item["media"]], "at": item["at"]}}]
        if "duration" in item:
            ops.append({"tool": "set_duration", "args": {"clip": {"$ref": "0.id"}, "duration": item["duration"]}})
        mcp.must("apply", {"ops": ops})
    before = mcp.must("edit_report", {"audio": True, "limit": 200})
    state = {"task": task["id"], "media": folder, "before": before,
             "history": mcp.must("list_history", {"limit": 1}).get("current")}
    with open(os.path.join(folder, "eval-state.json"), "w") as f:
        json.dump(state, f, indent=1)
    print(f"Project built for {task['id']}: {before.get('counts')} findings, verdict {before.get('verdict')}.")
    print(f"State: {os.path.join(folder, 'eval-state.json')}\n")
    print("Give the agent this prompt:\n")
    print(task["prompt"])
    print(f"\nThen: python3 run.py check {task['id']} --state {os.path.join(folder, 'eval-state.json')} --url ... --token ...")


def lookup(obj, path):
    for part in path.split("."):
        if isinstance(obj, list):
            obj = obj[int(part)]
        elif isinstance(obj, dict) and part in obj:
            obj = obj[part]
        else:
            return None
    return obj


def compare_values(have, op, want):
    if have is None:
        return False
    return {"==": have == want, "!=": have != want, "<": have < want, "<=": have <= want,
            ">": have > want, ">=": have >= want}[op]


def check(mcp, task, state_path, out_path):
    state = {}
    if state_path:
        with open(state_path) as f:
            state = json.load(f)
    rows, passed = [], 0
    reports = {}
    for c in task["checks"]:
        report = mcp.call(c["op"], c.get("args", {}))
        reports[c["op"]] = report
        for path, op, want in c["expect"]:
            if isinstance(want, str) and want.startswith("$before."):
                want = lookup(state.get("before", {}), want[len("$before."):])
            have = lookup(report, path)
            ok = compare_values(have, op, want)
            passed += ok
            rows.append({"check": f"{c['op']}.{path} {op} {want}", "have": have, "pass": ok})
    diff = None
    if state.get("history") is not None:
        diff = mcp.call("history_diff", {"from": state["history"]})
    result = {"task": task["id"], "time": time.strftime("%Y-%m-%dT%H:%M:%S"), "passed": passed,
              "total": len(rows), "rows": rows, "reports": reports,
              "changes": diff.get("clips") if isinstance(diff, dict) else None}
    for r in rows:
        print(("PASS " if r["pass"] else "FAIL ") + r["check"] + f"  (have {r['have']})")
    print(f"\n{passed}/{len(rows)} checks passed")
    if out_path:
        os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
        with open(out_path, "w") as f:
            json.dump(result, f, indent=1)
        print(f"Saved {out_path}")
    return result


def compare(a_path, b_path):
    with open(a_path) as f:
        a = json.load(f)
    with open(b_path) as f:
        b = json.load(f)
    print(f"{a['task']}: {a['passed']}/{a['total']} -> {b['passed']}/{b['total']}")
    rows_b = {r["check"]: r for r in b["rows"]}
    for r in a["rows"]:
        other = rows_b.get(r["check"])
        if other is None:
            continue
        mark = "=" if r["pass"] == other["pass"] else ("+" if other["pass"] else "-")
        print(f" {mark} {r['check']}: {r['have']} -> {other['have']}")
    for key in ("fail", "warn", "info"):
        ca = (a["reports"].get("edit_report") or {}).get("counts", {}).get(key)
        cb = (b["reports"].get("edit_report") or {}).get("counts", {}).get(key)
        if ca is not None or cb is not None:
            print(f"   edit_report {key}: {ca} -> {cb}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", choices=["setup", "check", "compare", "list"])
    ap.add_argument("names", nargs="*")
    ap.add_argument("--url", default=os.environ.get("DAFIN_MCP_URL", "http://127.0.0.1:4731/mcp"))
    ap.add_argument("--token", default=os.environ.get("DAFIN_MCP_TOKEN", ""))
    ap.add_argument("--media", help="your recording, for tasks that need one")
    ap.add_argument("--state", help="eval-state.json written by setup")
    ap.add_argument("--out", help="where check writes its JSON")
    args = ap.parse_args()
    if args.command == "list":
        for name in sorted(os.listdir(os.path.join(HERE, "tasks"))):
            t = load_task(os.path.join(HERE, "tasks", name))
            print(f"{t['id']:16} {t['title']}")
        return
    if args.command == "compare":
        if len(args.names) != 2:
            sys.exit("compare needs two result files")
        compare(*args.names)
        return
    if not args.names:
        sys.exit("name a task (run.py list)")
    mcp = Mcp(args.url, args.token)
    task = load_task(args.names[0])
    if args.command == "setup":
        setup(mcp, task, args.media)
    else:
        check(mcp, task, args.state, args.out)


if __name__ == "__main__":
    main()
