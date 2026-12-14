# Building Mini Map Quest

The program is plain C++17 against the Windows API (no third-party libraries). `src/build.sh` concatenates the `part*.cpp` files into one translation unit and links statically.

## On Windows (MSYS2) - what CI does
1. Install [MSYS2](https://www.msys2.org/), open the **MSYS2 MINGW64** shell, `pacman -S --needed mingw-w64-x86_64-gcc`.
2. `cd src && MMQ_TOOL_PREFIX= ./build.sh` (empty prefix: `g++` / `windres` of the MINGW64 shell).

## On Linux (cross compile)
`sudo apt install g++-mingw-w64-x86-64-win32` (or posix), then `cd src && ./build.sh` (prefix `x86_64-w64-mingw32-`).

Output: `src/MiniMapQuest.exe` (SHA-256 is printed). Build settings: `DATA_PATH=SRGlive/MiniMapQuest-mapdata/releases/download/mapdata/MiniMapQuest-mapdata.zip ./build.sh`
changes the first-run download address.

## Checks
- `python tools/check_version.py` - version is the same in `MMQ_VER`, `MiniMapQuest.rc`, the manifest and `.signpath/artifact-configuration.xml`.
- `python tools/audit.py --repo . --exe src/MiniMapQuest.exe` - forbidden-content gate (private paths, credentials, third-party site names). CI runs it on every push.
- Built-in self tests: `MiniMapQuest.exe --win-selftest <out.txt>` etc. (need the map data next to the exe).

## Package
`python tools/package_release.py src/MiniMapQuest.exe dist` writes `dist/MiniMapQuest_<version>.zip` (exe, README, LICENSE, PRIVACY, notices, docs) and a `.sha256`. Add `--with-mapdata <stage>` (a folder with maps/, data/quests/ and MAPDATA_LICENSE.txt, same layout as the map-data pack) and `--name MiniMapQuest-<ver>-full.zip` for a FULL zip that works offline.
