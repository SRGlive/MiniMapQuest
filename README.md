# Mini Map Quest

A free, open-source, **unofficial** map companion for *Escape from Tarkov* on Windows 10/11. It shows your current map with
loot spots, extracts, spawns, quest objectives, your pins and your route, and lets friends see each other on the map in
a private room (multiplayer).

> Unofficial fan tool. Not affiliated with, endorsed by or connected to Battlestate Games. *Escape from Tarkov* is a
> trademark of Battlestate Games Limited. No game assets are included.

[![MMQ.live Discord](https://img.shields.io/badge/Discord-MMQ.live-5865F2?logo=discord&logoColor=white)](https://discord.gg/W92PBZqf2f)

## What it does

- Map window (resizable, always-on-top option), mini HUD, and a large in-game map on the Tarkov monitor.
- Loot containers, loose-loot spawns, keys, extracts, transits, spawn areas, locked doors, floors (Num9 / Num3, or Home / End with the laptop arrow-key scheme). Map Control on the bottom bar switches Numpad, Laptop and Custom keys.
- Screenshot markers: press your Tarkov screenshot key and MMQ reads your position from the screenshot **file name**
  (the game writes it there). **Markers** on the bottom bar chooses Tracks (default, a route), Pins, or Off (pause).
  On maps with several floors each pin, each friend's marker and the newest route point are labelled with the player name and a short floor code (`Player1 -g`, `Player1 -2f`, `Player1 -u`; the name is `[share] name=`, or You). Earlier points where the route changes floor stay short (`g`, `2f`, `u`).
- Quest manager (PvE / PvP / seasonal), notes and your own map spots.
- Optional multiplayer: friends as coloured arrows with their routes, pings and a shared team layer. End-to-end encrypted,
  no account, no server of ours (public MQTT brokers are used).
- Optional raid summary maps. OBS mode is on by default (plain windows for Window Capture).

How it gets its information (nothing else): the Escape from Tarkov **log files** (to know which map you are on), the
**file names** of your screenshots, whether `EscapeFromTarkov.exe` is running (process list and window position; no handle to the
game process is opened). It does **not** read or write game memory, inject code, hook the game, or send keys/mouse to it.

## Install

1. Download the zip from the [Releases](../../releases) page, unzip it into a folder you can write to
   (for example `C:\Users\<you>\MiniMapQuest`, not Program Files).
2. Run `MiniMapQuest.exe`. On the **first run**:
   - a privacy notice appears and lets you switch multiplayer off for good;
   - MMQ asks before getting the **map data** (about 320 MB): **Download** it, or **Load from file...** from a zip someone shared (tray menu: Import / Export map data). The map art and data are *not* part of this repository or the
     signed program: they come from the [tarkov.dev](https://tarkov.dev) community project under their own licences
     (non-commercial). See [docs/MAPDATA.md](docs/MAPDATA.md), including how to install the data by hand.
3. Press the **?** button on the map window for the built-in help (setup, hotkeys, multiplayer step by step).

More: [docs/GUIDE.md](docs/GUIDE.md).

## Controls

Map Control on the bottom bar switches between Numpad, Laptop and Custom keys. Press **?** for the full list of hotkeys.

> **Important:** Keep your keyboard's Num Lock ON. With Num Lock off, Windows sends the number pad as arrow, Home, and End keys and the Num 0–9 map controls won't respond (Num * + - / still work). The Numpad Lock button at the top of Mini Map Quest turns red when your keyboard's Num Lock is off, and returns to normal when you turn it on.

## Uninstall

MMQ has no installer and installs nothing: it writes no registry keys, adds no startup entry, service or scheduled task, and
changes no system settings. To remove it, exit it (tray icon > Exit) and delete its folder. Your pins, notes and settings are in
that same folder (copy `pins\`, `data\` and `MiniMapQuest.ini` first if you want to keep them).

## Code signing policy

Free code signing provided by [SignPath.io](https://signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- **What is signed:** only `MiniMapQuest.exe`, built from this repository by the GitHub Actions workflow
  [`release.yml`](.github/workflows/release.yml) on a GitHub-hosted Windows runner from a tagged commit. Builds made on a
  personal computer, and the unsigned CI artifacts of ordinary commits, are never signed. The map-data pack is plain data and is not signed.
- **Team roles:**
  - Committers and reviewers: [SRGlive](https://github.com/SRGlive) (Richard George) - all changes, including pull requests from others, are reviewed by a team member before merging.
  - Approvers: [SRGlive](https://github.com/SRGlive) - every signing request is approved manually in SignPath.
  - All team members use multi-factor authentication for GitHub and SignPath.
- **Privacy policy:** see below and [PRIVACY.md](PRIVACY.md).
- Signed files carry the product name "Mini Map Quest" and one product version per release (checked by SignPath).

> Until the first signed release exists, the Releases page offers unsigned builds only; Windows will show an "unknown publisher" warning for them.

## Privacy policy

Mini Map Quest has no accounts, no telemetry, no analytics, no ads and no update checks. It transfers information to other
networked systems only when you ask for it: (1) the map-data download you approve on first run (a plain HTTPS download from the
project's GitHub release page), (2) Update quests, only after you click it (a download of the public quest list from tarkov.dev;
your progress stays on this PC) and Update loot from tarkov.dev, only after you click it (a download of public loot spots from json.tarkov.dev, no prices), and (3) multiplayer, only after you create or join a room: your chosen display name, map, position
and route, pings and team-layer edits, end-to-end encrypted with a key made from the room code, sent through a free public MQTT broker
(EMQX or HiveMQ; they can see your IP address and message timing). Multiplayer can be switched off completely (first-run notice, or
Multiplayer menu > *Allow multiplayer*). Details and third-party policies: [PRIVACY.md](PRIVACY.md).

## Build from source

See [docs/BUILDING.md](docs/BUILDING.md). In short: MinGW-w64 (GCC 12+), `cd src && ./build.sh`. Releases and signing: [docs/RELEASING.md](docs/RELEASING.md).

## Community & Support

Questions, bug reports, setup help and updates: join the **[MMQ.live Discord](https://discord.gg/W92PBZqf2f)**.

## License

Source code, build scripts and documentation: [MIT](LICENSE), copyright (c) 2026 Richard George (SRGlive). Third-party components and the separately
downloaded map data: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Contributing: [CONTRIBUTING.md](CONTRIBUTING.md). Security: [SECURITY.md](SECURITY.md).
