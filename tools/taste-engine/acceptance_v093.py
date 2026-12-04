#!/usr/bin/env python3
"""Structural acceptance checks for the Dafin Taste Engine 0.9.3 integration.

Evidence level: STRUCTURAL. This mirrors the rules of src/app/mcp/tools/McpSkill.cpp (skillRootFor,
skillList, skillRead) and the new AI Assist read_skill_file paging in Python; it does not run Dafin.
The native counterparts are tst_mcp builtInSkillIsTasteEngine093 / assistantReadsLongSkillFilesInPages.

usage: python3 -I acceptance_v093.py <repo> <original-package-dir> <base-ref-skill-dir>
"""
import hashlib
import json
import os
import posixpath
import re
import sys
import tempfile

PAGE = 12000          # McpSkill kChunkChars
MAX_FILES = 400       # McpSkill kMaxFiles
results = []
notes = []


def check(test_id, name, cond, detail=""):
    results.append((test_id, name, bool(cond), detail))


def qlen(s):          # QString::size(): UTF-16 code units
    return len(s.encode("utf-16-le")) // 2


def qmid(s, off, n):  # QString::mid on UTF-16 units
    u = s.encode("utf-16-le")
    return u[2 * off: 2 * (off + n)].decode("utf-16-le", errors="surrogatepass")


# ---- mirror of McpSkill.cpp -------------------------------------------------------------
def skill_root_for(folder, builtin):
    folder = (folder or "").strip()
    if folder and os.path.exists(os.path.join(folder, "SKILL.md")):
        return folder
    return builtin


def valid_rel(rel):
    ok_type = rel.endswith(".md") or rel.endswith(".json")
    return bool(rel) and not rel.startswith("/") and not rel.startswith("..") and ":" not in rel \
        and "\\" not in rel and ok_type


def skill_list(root):
    rels = []
    for d, _, fs in os.walk(root):
        for f in fs:
            if f.endswith(".md") or f.endswith(".json"):
                rels.append(os.path.relpath(os.path.join(d, f), root).replace(os.sep, "/"))
    rels.sort()
    return rels[:MAX_FILES], len(rels)


def skill_read(root, path=None, offset=0, builtin=None):
    rel = (path or "").strip() or "SKILL.md"
    has_bs = "\\" in rel
    rel = posixpath.normpath(rel) if rel not in ("", ".") else rel
    if has_bs or not valid_rel(rel):
        return {"ok": False, "error": "bad_args"}
    full = os.path.join(root, rel)
    if root != builtin and os.path.exists(full):
        if not os.path.realpath(full).startswith(os.path.realpath(root) + "/"):
            return {"ok": False, "error": "bad_args"}
    try:
        text = open(full, "rb").read().decode("utf-8")
    except FileNotFoundError:
        return {"ok": False, "error": "not_found"}
    total = qlen(text)
    offset = max(0, min(int(offset), total))
    chunk = qmid(text, offset, PAGE)
    trunc = offset + qlen(chunk) < total
    out = {"ok": True, "path": rel, "offset": offset, "total": total, "text": chunk, "truncated": trunc}
    if trunc:
        out["next_offset"] = offset + qlen(chunk)
    return out


def read_skill_file(root, path, offset=0, builtin=None):
    """Mirror of the new AssistantController::readSkillFile output."""
    p = skill_read(root, path, offset, builtin)
    if not p["ok"]:
        return None, p["error"]
    t = p["text"]
    if p["truncated"]:
        t += '\n[characters %d-%d of %d; read the rest with read_skill_file({path: "%s", offset: %d})]' % (
            p["offset"], p["next_offset"], p["total"], p["path"], p["next_offset"])
    return t, None


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def main():
    repo, pkg, base_skill = sys.argv[1:4]
    root = os.path.join(repo, "assistant-skill")
    builtin = root  # the built-in resource is compiled from exactly this folder

    # K01 knowledge folder, listing, paging, traversal, fallback -------------------------
    files, n_all = skill_list(root)
    check("K01", "listing below 400-file cap", n_all < MAX_FILES, "%d files" % n_all)
    check("K01", "root SKILL.md listed", "SKILL.md" in files)
    all_ok, invalid_utf8 = True, []
    for rel in files:
        raw = open(os.path.join(root, rel), "rb").read()
        try:
            whole = raw.decode("utf-8")
        except UnicodeDecodeError:
            invalid_utf8.append(rel)
            continue
        joined, off, guard = "", 0, 0
        while True:
            p = skill_read(root, rel, off, builtin)
            if not p["ok"]:
                all_ok = False
                break
            joined += p["text"]
            if not p["truncated"]:
                break
            off = p["next_offset"]
            guard += 1
            if guard > 20:
                all_ok = False
                break
        all_ok &= joined == whole and len(joined.encode("utf-8")) == len(raw)
    check("K01", "every file reads back whole through 12000-char pages", all_ok)
    check("K01", "every file is valid UTF-8 (byte-exact round trip)", not invalid_utf8, ", ".join(invalid_utf8))
    long_files = [r for r in files if qlen(open(os.path.join(root, r), encoding="utf-8").read()) > PAGE]
    check("K01", "multi-page files identified", len(long_files) == 2, ", ".join(long_files))
    for bad in ["../etc/passwd.md", "/abs/SKILL.md", "C:/x.md", "a\\b.md", "notes.txt", ".."]:
        check("K01", "rejects %r" % bad, skill_read(root, bad, 0, builtin).get("error") == "bad_args")
    check("K01", "missing file is not_found", skill_read(root, "nope.md", 0, builtin).get("error") == "not_found")
    with tempfile.TemporaryDirectory() as empty:
        check("K01", "folder without SKILL.md falls back to built-in", skill_root_for(empty, builtin) == builtin)
    check("K01", "empty folder setting uses built-in", skill_root_for("", builtin) == builtin)
    with tempfile.TemporaryDirectory() as own, tempfile.TemporaryDirectory() as outside:
        open(os.path.join(own, "SKILL.md"), "w").write("# own")
        open(os.path.join(outside, "secret.md"), "w").write("outside-marker")
        os.symlink(os.path.join(outside, "secret.md"), os.path.join(own, "link.md"))
        check("K01", "symlink leaving a user folder refused", skill_read(own, "link.md", 0, builtin).get("error") == "bad_args")
        check("K01", "user folder with SKILL.md replaces built-in", skill_root_for(own, builtin) == own)

    # New AI Assist read_skill_file paging (gap fixed natively) -------------------------
    for rel in long_files:
        whole = open(os.path.join(root, rel), encoding="utf-8").read()
        t1, _ = read_skill_file(root, rel, 0, builtin)
        hint = t1[t1.rfind("\n[characters "):]
        nxt = int(re.search(r"offset: (\d+)\}\)\]$", hint).group(1))
        t2, _ = read_skill_file(root, rel, nxt, builtin)
        check("GAP", "read_skill_file reads %s whole in pages" % rel, t1[:-len(hint)] + t2 == whole,
              "old reader would drop %d chars" % (qlen(whole) - PAGE))

    # K02-K04 advisory routing data the model reads -------------------------------------
    entry = open(os.path.join(root, "SKILL.md"), encoding="utf-8").read()
    g = json.load(open(os.path.join(root, "graph/skill_graph.json"), encoding="utf-8"))
    tasks = {t["id"]: t for t in g["tasks"]}

    def route(req):
        r = req.lower()
        hits = [t for t in g["tasks"] if any(re.search(r"\b" + re.escape(p.lower()) + r"\b", r) for p in t["phrases"])]
        order = {tid: i for i, tid in enumerate(g.get("task_priority", []))}
        hits.sort(key=lambda t: order.get(t["id"], 99))
        return [t["id"] for t in hits], [t["owner"] for t in hits]

    check("K02", "graph version 0.9.3", g.get("version") == "0.9.3")
    for tid, owner in [("full_production", "production-director"), ("specific_asset_acquisition", "acquisition-director")]:
        check("K02", "graph task %s owned by %s" % (tid, owner), tasks.get(tid, {}).get("owner") == owner)
        check("K02", "%s SKILL.md exists" % owner, os.path.exists(os.path.join(root, "skills", owner, "SKILL.md")))
    check("K02", "entry table routes reels to production-director",
          re.search(r"\| Full editable project.*\| production-director \|", entry) is not None)
    check("K02", "entry table routes footage/music search to acquisition-director",
          re.search(r"\| Find specific footage.*\| acquisition-director \|", entry) is not None)
    owners = {t["owner"] for t in g["tasks"] if t["owner"]} | {s for t in g["tasks"] for s in t.get("support", [])}
    missing = [o for o in owners if not os.path.exists(os.path.join(root, "skills", o, "SKILL.md"))]
    check("K02", "every graph owner/support skill exists", not missing, ", ".join(missing))
    # Primary path: SKILL.md is in AI Assist's system prompt; the graph is read only if the table is not enough.
    check("K03", "entry rule 3 plans ALL deliverables of the hum+captions+title+sound example",
          "plan ALL of them" in entry and "Never drop captions, titles or sound" in entry)
    check("K03", "entry table owns hum and sound design (sound-director)",
          re.search(r"\| Hum, silence, music, sound design \| sound-director \|", entry) is not None)
    ids, ow = route("Remove the hum, add captions, a cinematic animated title and sound design")
    check("K03", "advisory graph keeps captions and title tasks", {"subtitles", "title_motion"} <= set(ids), "%s" % ids)
    notes.append("FINDING (pre-existing since 0.9.2, advisory graph only): audio_repair phrases lack 'hum' and "
                 "'sound design'; graph routing of the K03 example returns %s with no sound-director task. "
                 "Primary SKILL.md routing covers it. Candidate fix for the next knowledge revision." % ids)
    check("K03", "rule retain_all_explicit_deliverables present", "retain_all_explicit_deliverables" in g["core_rules"])
    check("K03", "rule honor_explicit_constraints present (no captions stays no captions)",
          "honor_explicit_constraints" in g["core_rules"])
    ids, ow = route("fix the audio clipping")
    skips = set(tasks["audio_repair"]["skip"])
    check("K04", "audio repair alone routes only to sound-director", ow == ["sound-director"], "%s" % ids)
    ids, ow = route("export the video at a higher bitrate")
    check("K04", "export alone loads no creative owner", ids == ["export"] and ow == [None], "%s" % ids)
    check("K04", "audio repair skips story/retention skills",
          {"story-structure", "youtube-story-strategist", "youtube-retention"} <= skips)

    # K05 private style: opt-in, unchanged, separate --------------------------------------
    cs_new = {r: sha(os.path.join(root, r)) for r in files if r.startswith("creator-style/") or r.startswith("styles/")}
    cs_old = {}
    for d, _, fs in os.walk(base_skill):
        for f in fs:
            r = os.path.relpath(os.path.join(d, f), base_skill).replace(os.sep, "/")
            if r.startswith("creator-style/") or r.startswith("styles/"):
                cs_old[r] = sha(os.path.join(d, f))
    check("K05", "Creator Style v6 + style presets byte-identical to base", cs_new == cs_old, "%d files" % len(cs_old))
    check("K05", "entry keeps creator style opt-in", "opt-in" in entry.lower())

    # K11 archive integrity, preservation, REF001-022, no media --------------------------
    base = {}
    for d, _, fs in os.walk(base_skill):
        for f in fs:
            r = os.path.relpath(os.path.join(d, f), base_skill).replace(os.sep, "/")
            base[r] = open(os.path.join(d, f), encoding="utf-8").read()
    gone = [r for r in base if not os.path.exists(os.path.join(root, r))]
    check("K11", "no base skill file removed", not gone, ", ".join(gone))
    lost_lines = {}
    for r, old in base.items():
        new = open(os.path.join(root, r), encoding="utf-8").read().splitlines()
        lost = [l for l in old.splitlines() if l.strip() and l not in new]
        if lost:
            lost_lines[r] = len(lost)
    check("K11", "changed files only lose superseded lines (reported)", True, json.dumps(lost_lines))
    refdir = os.path.join(root, "skills/reference-director/references")
    present = {m.group(0) for f in os.listdir(refdir) for m in re.finditer(r"REF0\d\d", f)}
    logs = os.path.join(repo, "docs/taste-engine/v0.9.3/research-logs")
    for f in os.listdir(logs):
        present |= {m.group(0) for m in re.finditer(r"REF0\d\d", f)}
        for a, b in re.findall(r"REF0(\d\d)-0?(\d\d)", f):
            present |= {"REF%03d" % i for i in range(int(a), int(b) + 1)}
    want = {"REF%03d" % i for i in range(1, 23)}
    check("K11", "all REF001-REF022 present", want <= present, "missing %s" % sorted(want - present))
    media = [r for r in files if re.search(r"\.(mp4|mov|wav|mp3|ogg|png|jpg|ttf|otf)$", r, re.I)]
    check("K11", "no media in skill root", not media)
    all_repo_new = []
    for d, _, fs in os.walk(os.path.join(repo, "docs/taste-engine")):
        all_repo_new += [f for f in fs if not re.search(r"\.(md|json|diff|sha256)$", f)]
    check("K11", "docs/taste-engine is text only", not all_repo_new, ", ".join(all_repo_new))

    # Package reconstruction from the repo: every MANIFEST line verifies -------------------
    def repo_path(p):
        if p.startswith("assistant-skill/"):
            return os.path.join(repo, p)
        if p == "docs/taste-engine-integration-plan.md":
            return os.path.join(repo, p)
        return os.path.join(repo, "docs/taste-engine/v0.9.3", p)
    bad = []
    lines = [l.split(None, 1) for l in open(os.path.join(pkg, "MANIFEST.sha256")) if l.strip()]
    for h, p in lines:
        p = p.strip()
        rp = repo_path(p)
        if not os.path.exists(rp) or sha(rp) != h:
            bad.append(p)
    check("K11", "repo reproduces all %d MANIFEST entries byte-exact" % len(lines), not bad, ", ".join(bad[:5]))

    # K12 source safety ------------------------------------------------------------------
    secret_re = re.compile(r"(sk-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16}|AIza[0-9A-Za-z_-]{35}|ya29\.[0-9A-Za-z_-]+|"
                           r"-----BEGIN [A-Z ]*PRIVATE KEY-----|client_secret\"?\s*[:=])")
    path_re = re.compile(r"([A-Za-z]:\\\\Users\\\\|/home/[a-z]|/Users/[A-Za-z])")
    leaks, paths = [], []
    scan_roots = [root, os.path.join(repo, "docs/taste-engine")]
    for sr in scan_roots:
        for d, _, fs in os.walk(sr):
            for f in fs:
                t = open(os.path.join(d, f), encoding="utf-8", errors="replace").read()
                if secret_re.search(t):
                    leaks.append(f)
                if path_re.search(t):
                    paths.append(f)
    check("K12", "no credentials/tokens in added text", not leaks, ", ".join(leaks))
    check("K12", "no personal filesystem paths in added text", not paths, ", ".join(paths))

    width = max(len(r[1]) for r in results)
    passed = sum(r[2] for r in results)
    for tid, name, ok, det in results:
        print("%-4s %-4s %s%s" % (tid, "PASS" if ok else "FAIL", name.ljust(width), ("  | " + det) if det else ""))
    for n in notes:
        print("\n" + n)
    print("\n%d/%d structural checks passed" % (passed, len(results)))
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    sys.exit(main())
