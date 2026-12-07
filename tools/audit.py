#!/usr/bin/env python3
"""audit.py - forbidden-content gate for this repository, its git history and the built exe. Exit code 1 on any hit.

  audit.py --repo <dir> [--exe <MiniMapQuest.exe>] [--history] [--extra-terms <file>] [--author-name NAME] [--author-email-re REGEX]

* Scans every tracked/untracked-but-not-ignored text file of --repo (file names and contents, UTF-8 and UTF-16 views), the exe (ASCII + UTF-16 strings),
  and with --history the whole git history (every commit's patch, author/committer names and e-mails, messages, tag names).
* Generic rules below: third-party map-site names, build-machine/private paths, credentials, tokens.
* --extra-terms: a file with one extra regex per line (# comments). Used by the maintainer for personal terms (user names, personal full name, ...)
  that must not be written into a public repository, so the list itself is kept outside the repo.
* The 'richard' word is only allowed in the files listed in ALLOW_NAME (publisher / copyright holder name).
"""
import os, re, sys, subprocess, argparse
A = argparse.ArgumentParser(); A.add_argument("--repo", required=True); A.add_argument("--exe"); A.add_argument("--history", action="store_true")
A.add_argument("--extra-terms"); A.add_argument("--author-name", default="Richard George"); A.add_argument("--author-email-re", default=r"^([0-9]+\+)?[A-Za-z0-9-]+@users\.noreply\.github\.com$|^$")
O = A.parse_args(); REPO = os.path.abspath(O.repo)
j = lambda *p: "".join(p)   # patterns are assembled from pieces so this file does not match its own rules
GENERIC = [j("map\\s*", "genie"), j("map", "genie"), j("m", "g\\.io"), j("\\bi", "gn\\b"), j("i", "gn\\.com"), j("fan", "dom\\.com"),
           j("tarkov", "\\.help"), j("tarkov", "-market"), j("escapefrom", "tarkov\\.com"),
           "/workspace", "/home/", r"[A-Za-z]:\\Users\\(?!<you>|%|\\)[A-Za-z0-9._ -]+", r"\\AppData\\",
           r"(api[_-]?key|passwd|password|bearer|client[_-]?secret|secret[_-]?key)\s*[:=]\s*['\"]?[A-Za-z0-9/+_-]{6,}",
           r"gh[pousr]_[A-Za-z0-9]{30,}", r"github_pat_[A-Za-z0-9_]{20,}", r"AKIA[0-9A-Z]{16}", r"-----BEGIN [A-Z ]*PRIVATE KEY-----", r"xox[baprs]-[A-Za-z0-9-]{10,}"]
EXE_ONLY = ["x86_64-w64", r"C:\\Users\\(?!<you>)"]
EXTRA = []
if O.extra_terms: EXTRA = [l.strip() for l in open(O.extra_terms, encoding="utf-8") if l.strip() and not l.startswith("#")]
ALLOW_NAME = {"audit.py", "LICENSE", "README.md", "PRIVACY.md", "MiniMapQuest.rc", "THIRD_PARTY_NOTICES.md", "CONTRIBUTING.md", "CODEOWNERS"}
SKIP_SELF = {"tools/audit.py"}           # holds the generic rule list; still scanned for the --extra-terms
hits = []; nfiles = 0; nbytes = 0
def views(b):
    v = {"ascii": b.decode("latin-1")}
    if b"\x00" in b[:4096] or b[:2] in (b"\xff\xfe", b"\xfe\xff"):
        v["utf16"] = b.decode("utf-16-le", "ignore") + b[1:].decode("utf-16-le", "ignore")
    else: v["utf8"] = b.decode("utf-8", "ignore")
    return v
def check(label, text, rules, kind):
    for r in rules:
        for m in re.finditer(r, text, re.I):
            s = max(0, m.start() - 25); hits.append((label, kind, r if len(r) < 40 else r[:40] + "...", text[s:m.end() + 25].replace("\n", " ")))
            break
def git(*a): return subprocess.run(["git", "-C", REPO, *a], capture_output=True).stdout
# ---- working tree
lst = git("ls-files", "-co", "--exclude-standard", "-z").decode("utf-8", "replace").split("\0") if os.path.isdir(REPO + "/.git") else []
if not lst: lst = [os.path.relpath(os.path.join(d, f), REPO) for d, _, fs in os.walk(REPO) if ".git" not in d.split(os.sep) for f in fs]
for rel in sorted(x for x in lst if x):
    p = os.path.join(REPO, rel)
    if not os.path.isfile(p): continue
    b = open(p, "rb").read(); nfiles += 1; nbytes += len(b); rels = rel.replace("\\", "/")
    rules = ([] if rels in SKIP_SELF else GENERIC) + EXTRA
    check(rels, rels, rules, "name")
    for vn, t in views(b).items():
        check(rels, t, rules, vn)
        if re.search(r"\brichard\b", t, re.I) and os.path.basename(rels) not in ALLOW_NAME: hits.append((rels, vn, "name outside allow-list", ""))
# ---- exe
if O.exe:
    b = open(O.exe, "rb").read(); nbytes += len(b)
    for vn, t in views(b).items() | {("utf16", b.decode("utf-16-le", "ignore") + b[1:].decode("utf-16-le", "ignore"))}:
        check(os.path.basename(O.exe), t, GENERIC + EXE_ONLY + EXTRA, "exe-" + vn)
# ---- history
ncommits = 0
if O.history:
    ncommits = int(git("rev-list", "--all", "--count") or b"0")
    meta = git("log", "--all", "--format=%an|%ae|%cn|%ce|%s|%b%x00").decode("utf-8", "replace")
    for rec in meta.split("\0"):
        if not rec.strip(): continue
        f = rec.strip().split("|")
        if f[0] != O.author_name or f[2] != O.author_name: hits.append(("history", "author", "name != " + O.author_name, f[0] + "/" + f[2]))
        for e in (f[1], f[3]):
            if not re.match(O.author_email_re, e): hits.append(("history", "email", "not a noreply address", e))
    check("history-meta", meta, GENERIC + EXTRA, "msg")
    check("history-tags", git("tag", "-l").decode(), GENERIC + EXTRA, "tag")
    patch = git("log", "--all", "-p", "--no-color", "--text").decode("utf-8", "replace")
    nbytes += len(patch)
    # per-file blocks so a hit names the file
    for blk in re.split(r"(?m)^diff --git ", patch)[1:]:
        fn = blk.split("\n", 1)[0]
        if fn.replace("a/", "", 1).split(" b/")[0] in SKIP_SELF: check("history:" + fn, blk, EXTRA, "patch"); continue
        check("history:" + fn, blk, GENERIC + EXTRA, "patch")
        if re.search(r"\brichard\b", blk, re.I) and os.path.basename(fn.split(" b/")[-1]) not in ALLOW_NAME: hits.append(("history:" + fn, "patch", "name outside allow-list", ""))
print(f"AUDIT {REPO}: {nfiles} working-tree files, {nbytes/1e6:.2f} MB scanned" + (f", exe {os.path.basename(O.exe)}" if O.exe else "") + (f", git history {ncommits} commit(s)" if O.history else "") + f", {len(GENERIC)} generic + {len(EXTRA)} extra rules")
if hits:
    print(f"RESULT: FAIL ({len(hits)} hit(s))")
    for h in hits[:80]: print("  HIT", h)
    sys.exit(1)
print("RESULT: PASS (0 hits)")
