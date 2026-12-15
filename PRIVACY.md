# Privacy policy - Mini Map Quest

Last updated: 2026-12-13 (version 0.7.7)

**Short version:** Mini Map Quest (MMQ) has no accounts, no telemetry, no analytics, no ads, no crash reporting and no update checks.
It does not transfer any information to other networked systems unless you specifically ask for it: the one-time map-data download you
approve on the first run, a quest-list refresh after you click Update quests, and multiplayer after you create or join a room.

## What stays on your PC
Everything MMQ stores is in its own folder next to `MiniMapQuest.exe`: settings (`MiniMapQuest.ini`), a log (`MiniMapQuest.log`),
your pins and routes (`pins\`, `tracks\`), your notes and spots and quest progress (`data\`), downloaded map data (`maps\`).
Nothing in it is uploaded. Delete the folder to remove everything (see "Uninstall" in the README).

## What MMQ reads on your PC
- The *Escape from Tarkov* log files (to know which map you are on) and the **file names** of your screenshots (the game writes your
  in-game position into them). It does not read the images.
- Whether `EscapeFromTarkov.exe` is running and where its window is (process list + window list; no handle to the game process is opened).
- It does not read or write game memory, inject code, hook the game or send input to it.

## Network use (only when you ask)
### 1. Map-data download (first run, only after you click Yes)
MMQ downloads one zip and its checksum file with an HTTPS GET from the data-only GitHub repository SRGlive/MiniMapQuest-mapdata (its release page) (address in `[data] url` of the ini if you
want to point it elsewhere). GitHub (and its CDN) sees your IP address and the request, as with any download; MMQ sends no identifier
beyond a user-agent `MiniMapQuest/<version>`. The file is checked against its SHA-256 and unpacked next to the program. GitHub's policy:
<https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement>.

### 2. Quest refresh (only after you click Update quests)
Nothing is contacted until you click **Update quests** in the quest manager, or the matching tray item. There is no timer and no check at startup.
MMQ then sends one HTTPS POST to `api.tarkov.dev` (`/graphql`) with a quest query and the user-agent `MiniMapQuest/<version>`. The body is the query
itself: no account, no quest progress, no file names. If that endpoint answers that the GraphQL server is unavailable (tarkov.dev retired it), MMQ
instead downloads the public quest JSON with HTTPS GET from `json.tarkov.dev` (the PvE, PvP and PvP Seasonal task lists, plus the English names for
tasks, traders and maps). That is the same public data tarkov.dev publishes for its own site (<https://tarkov.dev/api>). Your completed quests, ticked
objectives and notes stay on this PC and are not uploaded. tarkov.dev (and its host) can see your IP address and the request, as with any download.
A failed refresh leaves the quest files as they were.

### 2b. Loot update (only after you click Update loot from tarkov.dev)
Nothing is contacted until you click **Update loot from tarkov.dev** (Loot menu or tray) and confirm. There is no timer and no check at startup.
MMQ then sends four HTTPS GET requests to `json.tarkov.dev` (tarkov.dev's public JSON API, which replaced its retired GraphQL API) with the user-agent `MiniMapQuest/<version>`:
`/regular/maps` (map loot positions and container types), `/regular/maps_en` (container names), `/regular/items` and `/regular/items_en` (item categories and key names; about 4 MB
on the wire, 26 MB unpacked). Nothing about you is sent: no account, no pins, no loot edits, no file names (the game mode in the path is regular, or pve / pvp-season if you set [lootdata] mode in the ini).
tarkov.dev's item file also lists market prices. MMQ reads only each item's id, type and category ids, discards everything else as it reads, and never keeps, stores or shows a price.
The result is converted on your PC and kept in `data\tarkovdev` (location, simple name, category, floor and one loose-loot type per spot). tarkov.dev (and its host) can see your IP address
and the request, as with any download. A failed update changes nothing and offers the map-data pack (section 1) or a pack from a file instead.

### 3. Multiplayer (only after you create or join a room)
Loot spots you add or change are shared with the room (end-to-end encrypted like everything else in a room): live while you are both there, and as a one-time catch-up of your newer loot edits when two players connect. Nothing is kept on any server; the file-based Back up / Sync loot layer never touches the network.
Nothing is sent until you join a room, and you can switch multiplayer off completely (first-run notice, or Multiplayer menu >
*Allow multiplayer (uses the network)*; `[privacy] multiplayer=0` in the ini). While you are in a room MMQ connects over TLS to a free public MQTT broker -
`broker.emqx.io` (EMQX) or `broker.hivemq.com` (HiveMQ), chosen by the first letter of the room code - with no username or password, and sends:

- a random player id (16 hex characters, created on your PC, no link to your Windows account), the **display name you type**, a colour, the MMQ version,
- your current map and a raid identifier (a time-stamp-style name),
- your **position, facing and route points** on that map when you take an in-game screenshot (you can set "Send my position and route" off to only watch),
- pings (with an optional short label) and team-layer edits (spots, notes, POIs you add to the shared layer).

Your Windows user name, file paths, IP address (by MMQ) and screenshot images are never sent. All message contents are end-to-end encrypted
(AES-256-GCM) with a key derived from the room code and published on a topic that is a hash of the code, so the broker and outsiders see random bytes
without the code. What the broker operator can still see: your **IP address**, the connection times and message sizes, and the hashed topic.
Anyone who has the room code can read and send in that room - share it only with people you trust and make a new room for a new group. Leaving the room stops all sending.
Third-party policies: EMQX <https://www.emqx.com/en/policy/privacy-policy>, HiveMQ <https://www.hivemq.com/privacy-policy/>.

## Children, retention, contact
MMQ itself keeps no server-side data. Whatever the brokers retain is governed by their policies. Questions: open an issue on the project page.
