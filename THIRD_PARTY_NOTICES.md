# Third-party notices

## In the signed program (`MiniMapQuest.exe`)
Every component of the program is either this project's own code (MIT, see LICENSE) or a system / runtime library:

| Component | Use | Licence |
|---|---|---|
| Windows API, GDI+, WinHTTP, CNG (bcrypt), Shell, COM audio interfaces | linked dynamically from the operating system | Windows system libraries (not redistributed) |
| MinGW-w64 C runtime and headers | statically linked | mingw-w64: ZPL 2.1 / public domain / BSD-style (permissive) |
| GCC runtime (libgcc, libstdc++) | statically linked | GPL-3.0-or-later **with the GCC Runtime Library Exception**, which permits linking into any-licensed programs |
| winpthreads (only if the build toolchain provides it) | statically linked | MIT / BSD-style |

No other third-party source or binary code is included. The JSON handling, the MQTT 3.1.1 packet code (the WebSocket and TLS layers are WinHTTP), and the
AES-256-GCM / PBKDF2 / SHA-256 usage (through Windows CNG), are written by this project.

## Not in the repository, not in the signed program: the map-data pack
Downloaded on first run (see [docs/MAPDATA.md](docs/MAPDATA.md)); personal, **non-commercial** use only. The pack is built from tarkov.dev's public data and the
sources it names. tarkov.dev publishes **no data licence** and we hold no written permission; where we do not know a licence we say so. The pack is a collection of
separate files, each under its own terms. The full notice (the same text ships inside the pack as `MAPDATA_LICENSE.txt`, and in the public data repository
<https://github.com/SRGlive/MiniMapQuest-mapdata> as `CREDITS.md`, with the CC BY-NC-SA 4.0 text in its `LICENSE`):

- **Map art of ten maps** (Customs, Factory, Ground Zero, Interchange, Lighthouse, Reserve, Shoreline, Streets of Tarkov, Terminal, Woods): by **Shebuka** (named by tarkov.dev as the author) and the
  contributors of [the-hideout/tarkov-dev-svg-maps](https://github.com/the-hideout/tarkov-dev-svg-maps) (thaddeus, Razzmatazzz, Hanzik, TheGlu3guy, LuccaAnthoine; see
  [contributors](https://github.com/the-hideout/tarkov-dev-svg-maps/graphs/contributors)). Licence: [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/)
  ([legal code](https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode)). **Changes made:** the SVGs were rendered by tarkov.dev into tiles, then downloaded, tiled and converted
  (JPG/PNG) and combined with Mini Map Quest definition files. Non-commercial; share-alike (the adapted files stay CC BY-NC-SA 4.0); offered as is. The source project forbids use
  of these assets in software built to cheat (in-game radars or ESP overlays, cheat-client maps, automation); Mini Map Quest reads only the screenshot file names and logs that
  Tarkov writes and never touches the game's memory or input.
- **The Lab and The Labyrinth map art**: credited by tarkov.dev to "Tarkov.dev"; **licence unknown / none found**. Included in good faith; removed on request. The CC terms above do not apply to them.
- **Map definitions, transforms, labels, floors**: [the-hideout/tarkov-dev](https://github.com/the-hideout/tarkov-dev) `src/data/maps.json`, MIT, Copyright (c) 2019 Oskar Risberg (full text in `MAPDATA_LICENSE.txt`).
- **Loot, loose-loot, spawn, extract, transit and door data**: tarkov.dev's data (produced by [tarkov-data-manager](https://github.com/the-hideout/tarkov-data-manager), whose GPL-3.0 covers its
  code, not this data). The loose-loot data comes from **Single Player Tarkov (SPT)**, author Refringe ([sp-tarkov/server-csharp](https://github.com/sp-tarkov/server-csharp); tarkov.dev reads the
  [SP-Tushonka fork](https://github.com/SP-Tushonka/server-csharp)), licensed CC BY-NC-SA 4.0: non-commercial, share-alike. We could not trace every field, so all layer and POI files are treated as CC BY-NC-SA 4.0.
  Converted by us into Mini Map Quest's text formats.
- **Loot downloaded in the app (Update loot from tarkov.dev, v0.7.7)**: the same kind of data, fetched on your click straight from tarkov.dev's public
  JSON API (`json.tarkov.dev`, <https://tarkov.dev/api>; it replaced tarkov.dev's retired GraphQL API) and converted on your PC into the same basic format (location, simple name, category, floor,
  one loose-loot type; no item lists, no spawn chances, no prices). Data courtesy of tarkov.dev; the loose-loot spawn points again originate from SPT,
  CC BY-NC-SA 4.0, so the same credit line and non-commercial, share-alike terms apply to `data\tarkovdev\*.txt`.

**Credit line for the basic loot locations:** Basic loot locations: container positions and loose-loot spawn points from tarkov.dev's public data (https://tarkov.dev); the loose-loot spawn points (the High Value Loose Loot, Loose Loot and Key spawn markers) originate from Single Player Tarkov (SPT) server data, which tarkov.dev's data manager downloads, CC BY-NC-SA 4.0 (https://creativecommons.org/licenses/by-nc-sa/4.0/). Per-item lists and spawn chances were removed. Spots you add yourself need no credit.
- **Quest lists**: tarkov.dev's API output; **licence unknown**. tarkov.dev names its sources as Tarkov Changes, the Escape from Tarkov Wiki (Fandom text is generally CC BY-SA 3.0),
  TarkovTracker/tarkovdata (no licence file) and its own scanners. Included in good faith; removed on request.
- Nothing in the pack comes from any other map website.

This is an unofficial, free, non-commercial fan project. It is not affiliated with or endorsed by Battlestate Games Limited, tarkov.dev or the-hideout. Takedown requests and questions:
<https://github.com/SRGlive/MiniMapQuest-mapdata/issues>. The maintainers of this repository do not claim ownership of any of that data.

## Game
*Escape from Tarkov* is a trademark of Battlestate Games Limited. This project is not affiliated with or endorsed by Battlestate Games and
contains no game logos, art, audio or models.

## Services MMQ can connect to (only on your request)
GitHub (map-data download), tarkov.dev (`api.tarkov.dev` and, if that GraphQL endpoint is unavailable, `json.tarkov.dev`) for a quest refresh you click, `json.tarkov.dev` for a loot update you click, and the EMQX public broker `broker.emqx.io` and HiveMQ public broker `broker.hivemq.com` (multiplayer). They are third-party services
with their own terms and privacy policies (see PRIVACY.md); they are not operated by this project.
