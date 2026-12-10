"""Compare runs: python -I compare.py <labelA> <labelB> [...]  -> C:\\perf\\results\\compare-<labels>.md

Per project: headline numbers, then the key steps aggregated over scenario groups
(seeks = S2 + S5.n-seeks, play = S3 + S5.n-play, edits = S4 + S5.n-edits): median of the
per-scenario p95 medians, worst max, over33 total. With exactly two labels a 'diff %' column.
"""
import sys, os, json, statistics, glob

labels = sys.argv[1:]
R = r"C:\perf\results"
GROUPS = {"seeks": ("S2", "-seeks"), "play": ("S3", "-play"), "edits": ("S4", "-edits")}
STEPS = {"seeks": ["seek.gui", "frame.latency.seek", "composite.work", "decode.wait", "gui.stall"],
         "play": ["composite.work", "frame.latency.play", "decode.wait", "gui.stall"],
         "edits": ["edit.finish", "edit.tracks", "edit.push", "snapshot.copy", "frame.latency.seek", "gui.stall"]}


def load(label, proj):
    p = os.path.join(R, label, proj + "-summary.json")
    return json.load(open(p)) if os.path.exists(p) else None


def group(res, g):
    first, suffix = GROUPS[g]
    return {n: s for n, s in res["scenarios"].items() if n == first or n.endswith(suffix)}


def agg(res, g, step):
    sc = [s["steps"][step] for s in group(res, g).values() if step in s["steps"]]
    if not sc:
        return None
    return (statistics.median(x["p95_median"] for x in sc), max(x["max"] for x in sc), sum(x["over33"] for x in sc))


def headline(res):
    sc = res["scenarios"]
    mcp_edit = [s["mcp_ms_median"] for n, s in sc.items() if (n == "S4" or n.endswith("-edits")) and s["mcp_ms_median"]]
    return {
        "open s": res["open_s"],
        "idle priv MB after open": sc["S1"]["end_private_mb"],
        "peak priv MB (whole run)": max(s["peak_private_mb"] for s in sc.values()),
        "priv MB after S5 idle": sc.get("S5-idle", {}).get("end_private_mb"),
        "CPU s, 20 s play (S3)": sc["S3"]["cpu_s"],
        "MCP ms per edit (median)": round(statistics.median(mcp_edit), 1) if mcp_edit else None,
        "export 60 s 1080p, s": res["export_s"],
        "save s (S7)": res["save_s"],
        "save history states": res["history_total"],
    }


def fmt(v):
    if v is None:
        return "–"
    if isinstance(v, tuple):
        return f"{v[0]:.1f} / {v[1]:.0f} / {v[2]}"
    return f"{v:g}" if isinstance(v, (int, float)) else str(v)


def diff(a, b):
    try:
        a = a[0] if isinstance(a, tuple) else a
        b = b[0] if isinstance(b, tuple) else b
        return f"{(b - a) / a * 100:+.0f}%" if a else "–"
    except Exception:
        return ""


projs = sorted({os.path.basename(p).replace("-summary.json", "") for l in labels
                for p in glob.glob(os.path.join(R, l, "*-summary.json"))})
L = [f"# Dafin perf: {' vs '.join(labels)}", "",
     "Steps: median of per-scenario p95 (ms) / worst max (ms) / over-33 ms count, over the scenario group "
     "(seeks = S2 + 3× S5 seeks, play = S3 + 3× S5 play, edits = S4 + 3× S5 edits).", ""]
two = len(labels) == 2
for proj in projs:
    rs = [load(l, proj) for l in labels]
    if not all(rs):
        continue
    L += [f"## {proj}", "", "| | " + " | ".join(labels) + (" | diff |" if two else " |"),
          "|---|" + "---|" * (len(labels) + (1 if two else 0))]
    hs = [headline(r) for r in rs]
    for k in hs[0]:
        vals = [h[k] for h in hs]
        L.append(f"| {k} | " + " | ".join(fmt(v) for v in vals) + (f" | {diff(*vals)} |" if two else " |"))
    for g, steps in STEPS.items():
        for st in steps:
            vals = [agg(r, g, st) for r in rs]
            if any(vals):
                L.append(f"| {g}: {st} | " + " | ".join(fmt(v) for v in vals) + (f" | {diff(*vals)} |" if two else " |"))
    L.append("")
out = os.path.join(R, f"compare-{'-vs-'.join(labels)}.md")
open(out, "w", encoding="utf-8").write("\n".join(L))
print("\n".join(L))
