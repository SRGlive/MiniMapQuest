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
Downloaded on first run (see [docs/MAPDATA.md](docs/MAPDATA.md)); personal, **non-commercial** use only because of the map art licence.

- Map definitions, transforms, labels, floors: [the-hideout/tarkov-dev](https://github.com/the-hideout/tarkov-dev) `src/data/maps.json`, MIT.
- Map tiles / images: `assets.tarkov.dev`; map art by Shebuka and other contributors credited by tarkov.dev, licensed
  [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/) (attribution, non-commercial, share-alike).
- Loot containers, loose-loot spawns, extracts, transits, spawns, locked doors, quests, item prices: dumps of the
  `tarkov-api` / `tarkov-data-manager` projects of the-hideout (<https://github.com/the-hideout>), GPL-3.0 projects; item prices are a one-day snapshot.
- Nothing in the pack comes from any other map website.

This project is not endorsed by the tarkov.dev maintainers. The maintainers of this repository do not claim ownership of any of that data.

## Game
*Escape from Tarkov* is a trademark of Battlestate Games Limited. This project is not affiliated with or endorsed by Battlestate Games and
contains no game logos, art, audio or models.

## Services MMQ can connect to (only on your request)
GitHub (map-data download), tarkov.dev (`api.tarkov.dev` and, if that GraphQL endpoint is unavailable, `json.tarkov.dev`) for a quest refresh you click, and the EMQX public broker `broker.emqx.io` and HiveMQ public broker `broker.hivemq.com` (multiplayer). They are third-party services
with their own terms and privacy policies (see PRIVACY.md); they are not operated by this project.
