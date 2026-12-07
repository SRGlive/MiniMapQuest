#!/usr/bin/env python3
"""build_datapack.py <staged-folder> <out-dir> [--date YYYY-MM-DD]
Packages the map-data pack that Mini Map Quest downloads on first run (see docs/MAPDATA.md).
The staged folder must contain  maps/  (and optionally data/quests/). Only these file types are allowed: .ini .txt .json .jpg .png
Every <map>.layers.txt / <map>.poi.txt must carry a 'source: tarkov.dev' provenance header. Writes MiniMapQuest-mapdata.zip + .sha256 (+ MAPDATA_LICENSE.txt inside).
The pack is DATA ONLY: never put program files in it."""
import sys, os, re, zipfile, hashlib, datetime
stage, out = sys.argv[1], sys.argv[2]
date = sys.argv[sys.argv.index("--date") + 1] if "--date" in sys.argv else datetime.date.today().isoformat()
OK = {".ini", ".txt", ".json", ".jpg", ".png"}
LIC = f"""Mini Map Quest map-data pack ({date})
=====================================
Everything in this pack comes from the tarkov.dev community project (https://tarkov.dev) and is used under its licences:
 - Map definitions, transforms, labels, floors: the-hideout/tarkov-dev src/data/maps.json (MIT).
 - Map images and tiles (assets.tarkov.dev): map art by Shebuka and other credited contributors, CC BY-NC-SA 4.0
   (https://creativecommons.org/licenses/by-nc-sa/4.0/) - attribution, NON-COMMERCIAL use only, share-alike.
 - Loot containers, loose-loot spawns, extracts, transits, spawns, locked doors, quests, item prices: dumps of the-hideout's tarkov-api /
   tarkov-data-manager projects (GPL-3.0 projects). Prices are a snapshot, not live.
This pack is an unofficial derivative; it is not endorsed by the tarkov.dev maintainers or by Battlestate Games Limited.
Escape from Tarkov is a trademark of Battlestate Games Limited. Share it only under CC BY-NC-SA 4.0 terms.
"""
bad = []; files = []
for top in ("maps", "data"):
    for dp, dn, fn in os.walk(os.path.join(stage, top)):
        for f in fn:
            p = os.path.join(dp, f); rel = os.path.relpath(p, stage).replace("\\", "/")
            if os.path.splitext(f)[1].lower() not in OK: bad.append(("file type", rel)); continue
            if top == "data" and not rel.startswith("data/quests/"): continue   # only the quest lists belong in the pack
            if re.search(r"\.(layers|poi)\.txt$", f) and "source: tarkov.dev" not in open(p, encoding="utf-8", errors="replace").read(900): bad.append(("no provenance header", rel))
            files.append((p, rel))
if not any(r.startswith("maps/") and r.endswith(".ini") for _, r in files): bad.append(("no maps/*.ini", stage))
if bad: print("FAIL"); [print(" ", b) for b in bad[:40]]; sys.exit(1)
os.makedirs(out, exist_ok=True); zp = os.path.join(out, "MiniMapQuest-mapdata.zip")
with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    zi = zipfile.ZipInfo("MAPDATA_LICENSE.txt", (2026, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED; z.writestr(zi, LIC)
    for p, rel in sorted(files, key=lambda x: x[1]):
        zi = zipfile.ZipInfo(rel, (2026, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED; zi.external_attr = 0o644 << 16
        z.writestr(zi, open(p, "rb").read())
h = hashlib.sha256(open(zp, "rb").read()).hexdigest(); open(zp + ".sha256", "w").write(f"{h}  MiniMapQuest-mapdata.zip\n")
print(zp, os.path.getsize(zp), "bytes,", len(files), "files, sha256", h)
