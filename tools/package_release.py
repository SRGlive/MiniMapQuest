#!/usr/bin/env python3
"""package_release.py <MiniMapQuest.exe> <outdir> [--name ZIPNAME] [--with-mapdata <stage>]
Builds the release zip (exe + docs) and its SHA-256 file. Deterministic timestamps.
  --name ZIPNAME         file name of the zip (default MiniMapQuest_<ver>.zip); the folder inside is always MiniMapQuest_<ver>/
  --with-mapdata <stage> FULL release: also puts the stock map data in the zip so it works offline without the first-run download.
                         <stage> must hold maps/ and data/quests/ (and optionally MAPDATA_LICENSE.txt), exactly the layout of the map-data pack.
                         Only .ini .txt .json .jpg .png are accepted; anything else under maps/ or any other data/ folder (your settings, pins,
                         tracks, logs, own loot/poi/notes, team data) is refused or skipped, never packaged."""
import sys, os, re, zipfile, hashlib
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]
def opt(name):
    if name in args:
        i = args.index(name); v = args[i + 1]; del args[i:i + 2]; return v
stage = opt("--with-mapdata"); zname = opt("--name")
exe, out = args[0], args[1]
ver = re.search(r'#define MMQ_VER L"([^"]+)"', open(f"{R}/src/part1.cpp", encoding="utf-8").read()).group(1)
os.makedirs(out, exist_ok=True); name = f"MiniMapQuest_{ver}"; zp = f"{out}/{zname or name + '.zip'}"
files = [(exe, "MiniMapQuest.exe")] + [(f"{R}/{p}", p) for p in ("README.md", "LICENSE", "PRIVACY.md", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md", "docs/GUIDE.md", "docs/MAPDATA.md")]
if stage:
    OK = {".ini", ".txt", ".json", ".jpg", ".png"}; bad = []; data = []
    for top in ("maps", "data"):
        for dp, dn, fn in os.walk(os.path.join(stage, top)):
            for f in sorted(fn):
                p = os.path.join(dp, f); rel = os.path.relpath(p, stage).replace("\\", "/")
                if top == "data" and not (rel.startswith("data/quests/") and rel.count("/") == 2): continue   # only the stock quest lists; never other data\ content
                if os.path.splitext(f)[1].lower() not in OK: bad.append(rel); continue
                if re.search(r"\.(layers|poi)\.txt$", f) and "source: tarkov.dev" not in open(p, encoding="utf-8", errors="replace").read(900): bad.append(rel + " (no provenance header)"); continue
                data.append((p, rel))
    if bad or not any(r.startswith("maps/") and r.endswith(".ini") for _, r in data): print("FAIL", bad[:20]); sys.exit(1)
    lic = os.path.join(stage, "MAPDATA_LICENSE.txt")
    if not os.path.isfile(lic): print("FAIL: MAPDATA_LICENSE.txt missing in", stage); sys.exit(1)
    files += [(lic, "MAPDATA_LICENSE.txt")] + sorted(data, key=lambda x: x[1])
with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED, compresslevel=9 if not stage else 6) as z:
    for src, arc in files:
        zi = zipfile.ZipInfo(f"{name}/{arc}", (2026, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED; zi.external_attr = 0o644 << 16
        z.writestr(zi, open(src, "rb").read())
h = hashlib.sha256(open(zp, "rb").read()).hexdigest(); eh = hashlib.sha256(open(exe, "rb").read()).hexdigest()
open(zp + ".sha256", "w").write(f"{h}  {os.path.basename(zp)}\n")
print(zp, os.path.getsize(zp), "zip sha256", h, "| exe sha256", eh, "|", len(files), "files")
