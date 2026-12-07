#!/usr/bin/env python3
"""package_release.py <MiniMapQuest.exe> <outdir>: the release zip (exe + docs) and its SHA-256 file. Deterministic timestamps."""
import sys, os, re, zipfile, hashlib
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
exe, out = sys.argv[1], sys.argv[2]
ver = re.search(r'#define MMQ_VER L"([^"]+)"', open(f"{R}/src/part1.cpp", encoding="utf-8").read()).group(1)
os.makedirs(out, exist_ok=True); name = f"MiniMapQuest_{ver}"; zp = f"{out}/{name}.zip"
files = [(exe, "MiniMapQuest.exe")] + [(f"{R}/{p}", p) for p in ("README.md", "LICENSE", "PRIVACY.md", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md", "docs/GUIDE.md", "docs/MAPDATA.md")]
with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for src, arc in files:
        zi = zipfile.ZipInfo(f"{name}/{arc}", (2026, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED; zi.external_attr = 0o644 << 16
        z.writestr(zi, open(src, "rb").read())
h = hashlib.sha256(open(zp, "rb").read()).hexdigest(); eh = hashlib.sha256(open(exe, "rb").read()).hexdigest()
open(zp + ".sha256", "w").write(f"{h}  {name}.zip\n")
print(zp, os.path.getsize(zp), "zip sha256", h, "| exe sha256", eh)
