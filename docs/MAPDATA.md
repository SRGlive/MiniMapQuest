# Map data

The map art and map data are **not** part of this repository and **not** inside the signed `MiniMapQuest.exe`. They are free community data
from the [tarkov.dev](https://tarkov.dev) project (licences in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md); the map art of ten maps is CC BY-NC-SA 4.0, so
**personal, non-commercial use only**; some parts have no known licence, see MAPDATA_LICENSE.txt in the pack). Mini Map Quest therefore fetches them separately, with your consent.

## Automatic (default)
On the first run MMQ shows a dark window with three choices: **Download**, **Load from file...** (a MiniMapQuest-mapdata.zip somebody shared with you, see below) and Close. Download then:
1. downloads `MiniMapQuest-mapdata.zip.sha256` and `MiniMapQuest-mapdata.zip` (about 320 MB) over HTTPS from
   `https://github.com/SRGlive/MiniMapQuest-mapdata/releases/download/mapdata/` (the public, data-only repository of this project: no program code in it);
2. checks the zip's SHA-256 against the `.sha256` file and throws the download away on a mismatch;
3. checks the zip's file list (see "Zip checks" below), unpacks it with MMQ's own unzip code (no tar.exe, no PowerShell) into a temporary folder, then moves `maps\` next to the exe (an existing `maps\` is renamed to
   `maps_old_<time>`, never deleted) and the `data\quests\*.json` quest lists only where you do not have that file yet (your quest progress is never overwritten);
   MMQ then closes - start it again to use the maps;
4. deletes its own temporary files. Nothing is installed and nothing downloaded is ever executed: the pack contains only `.ini`, `.txt`, `.json`, `.jpg`, `.png` files.

Run `MiniMapQuest.exe --download-data` to repeat it later (for a newer pack). Use `[data] url=https://...` in `MiniMapQuest.ini` to download from a different HTTPS address
(it needs a `.sha256` file beside it).

## Load from file / Import / Export (sharing the map data)
- **First run:** choose "Load from file..." and pick a MiniMapQuest-mapdata.zip. It is checked and unpacked exactly like the download. If a file named like the zip + `.sha256` sits beside it, it is verified against it.
- **Later (tray menu):** "Import map data from zip..." re-imports or updates the maps. MMQ unpacks the zip, closes, puts the new `maps` in place (the old one is kept as `maps_old_<time>`) and starts again. Your settings, pins, tracks and quest progress are not touched.
- **Tray menu > "Export map data to zip...":** writes your installed stock maps (`maps\`, with the licence text) as a MiniMapQuest-mapdata.zip you can hand to a friend. Settings, pins, tracks, logs, your own loot/poi/notes, team data and quest progress are never included
  (quest lists are left out of an export because they hold your progress; the receiver can use Update quests).
- Command line: `MiniMapQuest.exe --import-mapdata <zip>` (MMQ must not be running), `--export-mapdata <zip>`, `--mapdata-selftest <folder>`.
- The map art of ten maps and the loot/spawn data are CC BY-NC-SA 4.0: share them only under those terms (attribution, non-commercial, share-alike). The Lab and The Labyrinth art and the quest lists have no known licence. Keep MAPDATA_LICENSE.txt in any zip you share.

### Zip checks (before anything is unpacked)
Only `maps/`, `data/quests/<file>.json` and `MAPDATA_LICENSE.txt`; only `.ini .txt .json .jpg .png`; no absolute paths, `..`, backslashes, drive letters or duplicate names; no encryption or zip64; at most 60000 files and 4 GB unpacked;
at least one `maps/<map>.ini`; enough free disk space; every file's CRC-32 is verified while unpacking. A zip that fails is refused with a message and nothing is written outside MMQ's own temporary folder (which is removed).

## By hand
Download the two files from the `mapdata` release of <https://github.com/SRGlive/MiniMapQuest-mapdata>, check
`Get-FileHash .\MiniMapQuest-mapdata.zip -Algorithm SHA256` against the `.sha256` file, and unzip so that the `maps` folder sits **next to `MiniMapQuest.exe`**
(`...\MiniMapQuest\maps\customs.ini` and so on) and `data\quests` too if you want the quest lists. Start MMQ.

## What the pack contains
```
maps/<map>.ini  <map>.jpg  <map>.labels.txt  <map>.layers.txt  <map>.poi.txt   (one set per map)
maps/tiles/<map>/<zoom>/<x>_<y>.jpg                                            (zoomable map tiles)
maps/floors/<map>/...                                                         (floor overlays)
data/quests/quests_*.json  quest_locations_*.json                              (quest lists, progress reset)
MAPDATA_LICENSE.txt                                                           (attribution and licences)
```

## Building / publishing a pack (maintainer)
`python tools/build_datapack.py <staged-folder> <out-dir>` checks a staged folder (only allowed file types, provenance headers, forbidden strings), writes
`MiniMapQuest-mapdata.zip`, its `.sha256` and the licence file. Upload both files to the GitHub release tagged `mapdata` of the data-only repository SRGlive/MiniMapQuest-mapdata (the code repository stays separate).
Note: the scripts that *derive* the pack from the tarkov.dev dumps are not in this repository yet (open item; see docs/RELEASING.md).

## Where the loot spots come from
Checked 2026-12-14 against the tarkov.dev data dump the pack was built from (json.tarkov.dev, fetched 2026-10-03): every shipped loot spot (all 12 maps) is at exactly the position of a tarkov.dev loot container (container categories) or loose-loot spawn (High Value Loose Loot, Loose Loot, Key spawn categories). tarkov.dev builds its loose-loot spawns from Single Player Tarkov (SPT) server data (CC BY-NC-SA 4.0); container positions come from tarkov.dev's own map data. No loot data comes from any map website other than tarkov.dev. Per-item lists and spawn chances are not shipped.
