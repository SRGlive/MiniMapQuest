#!/usr/bin/env python3
"""Fails unless the version is identical in every place that carries it (SignPath enforces one product version per release).
Usage: check_version.py [--tag vX.Y.Z]"""
import re, sys, os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def rd(p): return open(os.path.join(R, p), encoding="utf-8").read()
# numeric 4-part versions: 0,8,0,0 -> 0.8.0 ; 0,89,0,0 -> 0.89
def numver(g):
    a, b, c, d = g
    return f"{a}.{b}" if c == "0" and d == "0" and len(b) > 1 else f"{a}.{b}.{c}"
v = {}
v["MMQ_VER (src/part1.cpp)"] = re.search(r'#define MMQ_VER L"([^"]+)"', rd("src/part1.cpp")).group(1)
rc = rd("src/MiniMapQuest.rc")
v["FILEVERSION"] = numver(re.search(r"FILEVERSION\s+(\d+),(\d+),(\d+),(\d+)", rc).groups())
v["PRODUCTVERSION"] = numver(re.search(r"PRODUCTVERSION\s+(\d+),(\d+),(\d+),(\d+)", rc).groups())
def strver(x):   # 0.8.0.0 -> 0.8.0 ; 0.89.0.0 -> 0.89 ; 0.9.1.0 -> 0.9.1
    x = re.sub(r"\.0\.0$", "", x)
    return x[:-2] if re.fullmatch(r"\d+\.\d+\.\d+\.0", x) else x
v["FileVersion string"] = strver(re.search(r'"FileVersion", "([^"]+)"', rc).group(1))
v["ProductVersion string"] = re.search(r'"ProductVersion", "([^"]+)"', rc).group(1)
v["manifest"] = strver(re.search(r'name="MiniMapQuest" version="([\d.]+)"', rd("src/MiniMapQuest.manifest")).group(1))
v["signpath product-version"] = re.search(r'product-version="([^"]+)"', rd(".signpath/artifact-configuration.xml")).group(1)
v["CHANGELOG top"] = re.search(r"^## (\d+\.\d+(?:\.\d+)?)", rd("CHANGELOG.md"), re.M).group(1)
if "--tag" in sys.argv: v["git tag"] = sys.argv[sys.argv.index("--tag") + 1].lstrip("v")
for k, x in v.items(): print(f"{k:28} {x}")
if len(set(v.values())) != 1: print("FAIL: versions differ"); sys.exit(1)
print("OK: one version everywhere:", next(iter(v.values())))
