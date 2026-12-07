# Map data

The map art and map data are **not** part of this repository and **not** inside the signed `MiniMapQuest.exe`. They are free community data
from the [tarkov.dev](https://tarkov.dev) project (licences in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md); the map art is CC BY-NC-SA 4.0, so
**personal, non-commercial use only**). Mini Map Quest therefore fetches them separately, with your consent.

## Automatic (default)
On the first run MMQ asks "Download now?" and then:
1. downloads `MiniMapQuest-mapdata.zip.sha256` and `MiniMapQuest-mapdata.zip` (about 320 MB) over HTTPS from
   `https://github.com/SRGlive/MiniMapQuest/releases/download/mapdata/` (the data release of this project);
2. checks the zip's SHA-256 against the `.sha256` file and throws the download away on a mismatch;
3. unpacks it into a temporary folder with Windows' built-in `tar.exe`, then moves `maps\` next to the exe (an existing `maps\` is renamed to
   `maps_old_<time>`, never deleted) and the `data\quests\*.json` quest lists only where you do not have that file yet (your quest progress is never overwritten);
   MMQ then closes - start it again to use the maps;
4. deletes its own temporary files. Nothing is installed and nothing downloaded is ever executed: the pack contains only `.ini`, `.txt`, `.json`, `.jpg`, `.png` files.

Run `MiniMapQuest.exe --download-data` to repeat it later (for a newer pack). Use `[data] url=https://...` in `MiniMapQuest.ini` to download from a different HTTPS address
(it needs a `.sha256` file beside it).

## By hand
Download the two files from the project's `mapdata` release, check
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
`MiniMapQuest-mapdata.zip`, its `.sha256` and the licence file. Upload both files to the GitHub release tagged `mapdata`.
Note: the scripts that *derive* the pack from the tarkov.dev dumps are not in this repository yet (open item; see docs/RELEASING.md).
