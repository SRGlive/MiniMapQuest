# Mini Map Quest - guide

This guide matches the in-app help (the `?` button) with more detail. Version 0.9.7.

## 1. What Mini Map Quest is
Mini Map Quest (MMQ) is a Tarkov map overlay for Windows. It shows the current map with loot,
extracts, spawns, your pins and your track, a quest manager, a small mini HUD and a large In-game
map. It reads the EFT log files and your screenshot folder, checks whether EscapeFromTarkov.exe is
running (process list and window position only; no handle to the game is opened). It never injects
code, reads game memory or sends input to the game, plays no sounds and changes no audio settings.

## 2. Setup
- Install: there is no installer. Unzip the release zip into a normal folder you can write to, e.g.
C:\Users\<you>\MiniMapQuest. Do not run it from inside the zip and do not use Program Files:
MiniMapQuest.ini, pins, data and tracks are kept next to MiniMapQuest.exe.
- First run: a privacy notice asks whether multiplayer may be available (you can switch it off for
good), then MMQ asks how to get the map data: Download (about 320 MB) or Load from file... (see MAPDATA.md). A dark window
then asks you to browse to the Escape from Tarkov Screenshots folder (Skip leaves that for next
time). It also notes that screenshots are taken by you, or by a keyboard macro in your own device
software. The path is saved in [tarkov] screenshots. Tray > Set Tarkov Screenshots folder changes it
later. Run `MiniMapQuest.exe --download-data` to repeat the map download. Tray menu: "Import map data from zip..." and "Export map data to zip..." update or share the maps.
- Start: double-click MiniMapQuest.exe. MMQ does not start with Windows. Starting it a second time
just brings the running one to the front. Getting started opens on every launch until you tick
"Don't show this on startup". The ? button next to minimise, or tray icon > Getting started / Help,
still opens it after that.
- A Windows warning on the first start of a very new release is possible: see Troubleshooting.
- Map detection: Auto reads the EFT logs. If the map is wrong or missing, use the Map button at the
bottom and pick it.
- Markers: press your screenshot key in Tarkov (default Insert). MMQ reads the position from the
screenshot name. Tracks (the default) extends your route. Pins drops a pin. Off pauses capture.
The Markers button on the bottom bar is where you choose. The same menu has Open save location,
and two-click Clear save location / Clear Tarkov screenshot folder (items go to the Recycle Bin).
**Save raid backups (copies screenshots + tracks; uses disk space)** is in Map Control, Markers and
Tray > Raid saves. It is off by default ([pins] auto_save_raid=0), including when an existing ini
does not have the key. When off, Clear pins, Clear track and new raids still work, but nothing is
saved to pin_backups. Existing backups remain, and you can still open them.
Turning raid backups on sets the size limit to 50 GB with automatic deletion of the oldest raid
backups. Tray > Raid saves shows the folder size and the effective limit, can change the folder,
and can set a size limit (Off, 5 GB, 10 GB, 20 GB, 50 GB). Choosing a limit lets you type AUTO DELETE
or choose Warn Only. While backups are on, MMQ also always keeps at least 10 GB or 5% of the backup
drive free, whichever is larger. It deletes the oldest raid backups when needed to stay above this
reserve, even if the size limit is Off or Warn Only. If that is not enough, it skips the backup and
shows a silent notice. Automatic cleanup permanently deletes old raid backup folders to free disk
space. Raid Recap in private builds needs raid backups for new raids; it can still recap an existing
backup manually.
- Settings live in MiniMapQuest.ini. Exit MMQ (tray icon > Exit) before editing it by hand, then
start it again.
- Minimap markers and extracts: Lyr > Match main map is on by default. Uncheck it to set separate minimap sizes for each layer. Lyr also has Minimap scale and indicator size and glow settings. The Extracts menu > Game mode follows the Tarkov log automatically or lets you choose PvE, PvP or PvP Seasonal.
- Updating: unzip the new version over/next to the old one; keep your MiniMapQuest.ini, pins, data
and tracks folders.

## 3. The map window

```
Drag                     Pan the map
Mouse wheel              Zoom (1x to 25x)
Click a marker           Info card (pin, extract, loot spot)
Right-click the map      Add a note, loot spot or POI; edit or delete one
Right-click a track dot  Delete, move, split, join, delete segment (see Track editing)
Ctrl+Z                   Undo the last track edit (up to 30)
F1                       Help overlay with every key (F1 or Esc closes)
```

The main map opens full screen on the monitor chosen in the tray (Full screen monitor). The Full
Screen button in the top bar turns that off; the window is then resizable, and its size and
position are saved. Top right: Numpad Lock, yellow Mini, ? (Getting started),
minimise, Full Screen, exit. Numpad Lock disables numpad and laptop map keys together (default unlocked).

Bottom buttons: Loot, POI, Spawns, Lyr, Map Control (map list, full screen and Numpad Lock are in
this menu), Zoom, Markers (Clear pins, Clear track, Clear multiplayer pins), Quests, Multiplayer.
Clear multiplayer pins removes teammates' pins only. The Getting
started window opens on every launch until you tick "Don't show this on startup". The ? button
still opens it after that. Hover a button for a tooltip. Floor buttons on the right switch floors
on maps that have them. On those maps every pin, every friend's marker and the newest point of your
route are labelled `Name -g`, `Name -2f` or `Name -u` (the name is `[share] name=`, or You). Earlier
points where the route changes floor stay short (`g`, `2f`, `u`). A map with no floor plans shows
the name only. The same labels are on the mini HUD.

## 4. Features
Extract selector. POI menu > Extract opens the Extracts menu. Check one or more exits or transits;
each checked extract gets a green ring, and an arrow points to it when it is off screen. The menu
stays open while you check extracts, switch All / PMC only / Scav only / Transit only, or tick
Only show selected extracts. Clear selected unchecks them. Esc, an outside click, or Extract again
closes the menu. The filter is saved in `[poi] extract_filter`.
Find (bottom-right of the bottom bar, or Ctrl+F) searches loot and BTR stops. Quests is beside it.
Category chips and typed slang such as hungry, salewa or btr pick the nearest match, ring it, and
point the mini-map edge glow at it.

Mini HUD. Num* (or the Mini button) shows a small always-on-top map with the same pins and route as
the main window, including the name and floor labels (`Name -g`). Right-click it for shape, zoom
and Sync zoom. Shapes: Circle, Square, Rectangle, Rounded rectangle and Hexagon. Square stays 1:1. Rectangle has sharp corners; drag any edge or corner to change its width and height independently, or use Shape > Width / Height or Map Control. Saved separately as w and h under [mini], with shape=rectangle. Opacity is
only `[mini] opacity` in the ini, and only while OBS mode is off. Hovering a marker shows its
description in a fixed bar at the bottom (or a corner on square shapes). [mini] tip = bar | corner | follow.

Buttons inside the mini map zoom, pan and lock hard snap. The centre button is lit while snap is on.
Pan pauses it. A new screenshot snaps both maps only when you have moved (more than 0.25 on x, y or z).
The same position leaves a paused snap paused. Panning the main map does not pause the mini map.
Tracks and Pins both centre on the new point. Switching between them keeps the last known position.

Quick Locate is in the Layers panel (`[mini] quick_locate`, `quick_locate_cat`, `quick_locate_route`).
Pick a loot category or Teammate. The QL button highlights the nearest container (this floor first),
then the next, then clears it. Teammate marks a buddy on this map with an X, a short `142 m NE` label,
a faint edge glow in their direction, and the same dashed route when Draw route to target is ticked.

Sync zoom (off by default): the mini HUD and the map window share one zoom. Tray or mini HUD menu.

In-game map (Num/): a large map on the Tarkov monitor. Pan and zoom keys work there too. Esc closes
it.

Num5 info: walks the nearest valuables, then keys, then caches, closest first, with a count such as
'Valuables 2/7'. Double-tap Num5 jumps to the next category. Num0 turns it off. [numpad] info_step =
items | category.

Track editing: right-click a track dot to delete it, move it (then click the new spot, Esc cancels),
split the line there, join it to the previous part, or delete a whole segment (asks first). Ctrl+Z
undoes. The first edit in any 10 minutes saves a copy of your pins first.

Spawns: the Spawns menu turns spawn types on and off; under Bosses and Other each name has its own
tick (for example hide one boss). Saved as [poi] spawn_hide.

UNTAR Spawns (0.9.2): the Season 2 UNTAR spawn points from tarkov.dev. Spawns > UNTAR Spawns or Layers > UNTAR Spawns turns them on or off (on by default, saved as [layer_styles] untar_on).
Markers are UN blue with a letter badge: P = UNTAR Patrol (circle), Q = UNTAR QRF (diamond), S = UNTAR Sniper (triangle), G = UNTAR Security (square).
Hover a marker for its type and zone, for example "UNTAR Security - Bear Camp". Update loot from tarkov.dev also refreshes these points (saved in data\untar).

Layers (Lyr): every map element on/off, size and colour. Quick Locate lives at the top of this panel. 'Party members (stub)' reads
pins\party.txt; 'Shared traces (stub)' is a placeholder for multiplayer sharing (nothing is sent;
see section 7).

Quest manager (Quests button or tray): PvE, PvP and PvP Seasonal tabs, objectives, notes, show on
map. The details pane shows the quest line; 'Lines...' lists quests by line. Until line data exists
every quest is grouped as '(no line data)'.

Update loot from tarkov.dev (Loot menu, or the tray) downloads the current loot spots for your installed maps
straight from tarkov.dev's public JSON API (json.tarkov.dev, which replaced the retired GraphQL API) when you click it: locations, simple names, categories,
floors and loose-loot types; no prices (the item file tarkov.dev serves lists them; MMQ discards them as it reads and keeps none), no item lists. It is kept in data\tarkovdev and read instead of the
map-data pack's loot (the pack files are not changed); your loot edits still apply on top. The progress window
shows the download; if tarkov.dev does not answer, MMQ says why and offers the map-data pack (download, or Load
from file). Tray > Use map-data pack loot again switches back. Loot data courtesy of tarkov.dev; loose-loot spots
from SPT (CC BY-NC-SA 4.0).

Update quests (the button in that window, or tray > Update quests from tarkov.dev) checks tarkov.dev
only when you click it. MMQ asks api.tarkov.dev for the quest list and, if that GraphQL endpoint is
unavailable, reads the same public lists from json.tarkov.dev (PvE, PvP and PvP Seasonal, including
season tasks). New quests are added and changed descriptions are updated. Your completed quests,
ticked objectives, notes and anything you typed by hand stay. Spots you already have stay when the
download has no position for them. The result is shown in the quest window and in the log. The time
of the last successful check is [quests] last_refresh in MiniMapQuest.ini. Nothing is sent on a
timer, and your progress is not uploaded.

OBS mode is on out of the box: the windows are plain so OBS Window Capture can see them. Tray >
'OBS mode' turns it off. `[overlay] opacity` and `[mini] opacity` apply only while it is off.
`[ingame] opacity` is the same for the in-game map.

## 5. Hotkeys

The **Map Control** button on the bottom bar (next to Multiplayer) opens one panel. Pick one scheme.
Only that scheme is registered. Numpad is the default and is unchanged. Choosing Laptop turns the
numpad keys off until you switch back. The same panel toggles the mini HUD, the in-game map, sync
zoom, full screen and Numpad Lock (the Mini button on the top bar is the same mini HUD switch).
Numpad Lock disables both the numpad keys and the laptop keys until you unlock it.

```
Numpad (NumLock on)                      Laptop (arrow keys)
Num+ / Num-          Zoom in / out       Ctrl+Up / Ctrl+Down
Num8 / 2 / 4 / 6     Pan                 Up / Down / Left / Right
Num9 / Num3          Floor up / down     Home / End
Num5                 Nearby loot info    Ctrl+Right
Num0                 Recenter            Ctrl+Left
Num*                 Mini HUD            Ctrl+Home
Num/                 In-game map         Ctrl+End
Ctrl+Num/            Cycle views         Ctrl+Page Down
```

Laptop timing is a little slower so the arrows are not twitchy: pan steps are 10% of the view, then
4% while the key is held, and at least 120 ms apart (numpad is 15% / 5% on every repeat). Zoom waits
260 ms (numpad 180). Floors wait 300 ms (numpad 220). Page Up and Page Down alone are left for
Tarkov's scope zeroing. Alt and Shift are not used.

Custom: in that panel, choose Custom, click a binding, press a key or combo (Esc cancels, Backspace
clears). Saved under [custom] in MiniMapQuest.ini. Reset custom keys restores the numpad defaults.
[controls] scheme=numpad|laptop|custom (default numpad).

F1 (map window focused) is the key overview. The ? button opens Getting started.

Values are virtual-key codes such as 0x6B, optionally with ctrl+, shift+ or alt+. A value MMQ cannot
read falls back to its default, and two actions on one key are reported in a notice and in
MiniMapQuest.log; the ini is not changed. Keys are only taken while a map view is shown.

MMQ does not press your screenshot key. Sending a key into Tarkov is something this app does not do.
Press it yourself, or use your keyboard or mouse software outside MMQ.

## 6. Troubleshooting
Windows says 'Windows protected your PC' (SmartScreen). Official releases are code-signed (free code
signing provided by SignPath.io, certificate by SignPath Foundation), but SmartScreen also weighs how
many people already ran a file, so a brand-new release can still show the prompt: click 'More info',
then 'Run anyway'. A build you compiled yourself, or a CI artifact, is unsigned and always shows it.

Smart App Control blocks an unsigned build ('This app has been blocked'). Smart App Control (Windows
11, Enforce mode) blocks unsigned apps and has no Run anyway button. MMQ does not change this
setting. Use the signed release from the Releases page.

My antivirus flags it. Check the file is the one published: PowerShell, in the folder,
Get-FileHash .\MiniMapQuest.exe -Algorithm SHA256 and compare it with the SHA256 on the release page.
MMQ is not packed or obfuscated and the whole source is in this repository. False positives can be
reported to the antivirus vendor.

The map window opens behind other windows. Tray icon > Show map (or click the tray icon). Since
0.5.9 the window is lifted above other windows even when Windows refuses to give it focus. It only
lifts itself when you ask (Show map) or open the In-game map (Num/).

OBS shows nothing or a black box. Turn on tray > OBS mode, then add a Window Capture source for
'Mini Map Quest' (and one for the mini HUD if you want it). If it is still black, try the capture
method 'Windows 10 (1903 and up)'. Transparent (layered) windows cannot be captured, which is why
OBS mode turns transparency off.

Wrong or no map. Map button > pick the map, or Map > Auto to follow the EFT logs again. Check
[tarkov] logs in the ini.

No pins when I press Insert. Markers must be Tracks or Pins (not Off). Tray > Set Tarkov Screenshots
folder if the shots are not picked up, and choose the folder Tarkov saves them in.

Numpad or laptop keys do nothing. Map Control (or the tray) has the scheme you expect; NumLock on for
the numpad; a map view is shown; check MiniMapQuest.log for 'hotkey' lines. Only one scheme is active.

Where is the log? Tray > Open log. When it grows over 4 MB it is moved (not deleted) to the logs
folder at start.

## 6b. Adding what you found (Loot menu)
- **Add loot found**: switch it on, click the map where you found it, type the item (free text), pick a basic category. It is saved on the floor you are looking at. Esc stops. Right-click a loot spot to edit, move (then click the new spot), rename, change category or floor, or delete it.
- Your edits live in a small file, data\\lootedits\\<map>.json, merged over the shipped loot every time the map loads; the shipped pack is never touched, so pack updates still arrive. **Reset loot edits** removes them (a copy goes to data_backups). Export map data to zip includes them; Import merges them.
- **Back up loot layer...** writes one small .mmqloot file (your edits, plus the team loot layer while you are in a room, each with author and time). **Sync with friend's loot...** merges a friend's file into yours: the same spot found twice is matched, the newest edit wins and keeps its author, new spots are ringed until your next sync. Send the file over Discord; it holds only loot spots.
- In a multiplayer room, loot edits sync live (author shown, last edit wins). When you connect, MMQ also asks each friend for the edits they made since your last sync with them and merges them automatically; a short toast says "Synced N loot spots from <name>". Only edits newer than the last sync are sent. **Share my loot edits to team** pushes your solo spots into the team layer.

## 7. Multiplayer (friends on the map)
Start a room. Tray > Multiplayer > 'Create a room'. MMQ makes a code like E-ABCD-EFGH-JKMN and
copies it to the clipboard. Send it to your friends yourself (Discord, text). Join. Tray >
Multiplayer > 'Join a room', paste the code, type your name. Stop. Tray > Multiplayer > 'Leave room'
stops all sending at once.

What you see. Friends are coloured arrows with names on the map window, mini HUD and In-game map,
with their route as a dashed line. Faded = not updated for over a minute; hollow with an arrow = on
another floor. Right-click the map > 'Ping here' shows a pulsing marker to everyone for 2 minutes.
Positions are sent when a player takes an in-game screenshot (Insert). Friends outside the view get
a small arrow at the edge; labels show distance and direction from your newest pin. Tray >
Multiplayer lists friends; click one to centre the map on them. 'Send my position and route' off =
only watch.

Privacy. Nothing is sent until you join a room; Multiplayer > 'Allow multiplayer (uses the network)' is a master switch (also asked at the first run). See PRIVACY.md. Messages go through a free public broker
(code letter E = EMQX, H = HiveMQ) over TLS and are encrypted with a key made from the room code, so
the broker only sees random bytes. Anyone with the code can join, so share it only with friends;
make a new room for a new group.

Friends need the same or newer MMQ, normal internet (no port forwarding) and possibly to deal with
a possible one-time Windows prompt (see Troubleshooting). If the connection drops, MMQ
keeps working and retries; the head line shows 'room offline'.

Team map layer. While in a room, everyone can add loot spots, POIs / extracts, notes and flags to a
shared team layer. Right-click the map > 'Add new items to: Team layer' (or Tray > Multiplayer),
then use the normal Add note / loot / POI items; they show with a teal ring for everyone in the
room. Right-click a team item to edit or delete it. 'Team: flag this item' marks a built-in item as
gone or wrong for the team; the built-in map data is never changed. If two people edit the same
item, the newest edit wins. Deletes can always be undone: right-click > 'Recent team changes /
restore' lists the last 50 changes; Ctrl+Z undoes your own last team edit. Edits made while offline
are sent when the room is back. Files: data\team\(room id)\(map).json and history.jsonl; one backup
a day in data_backups\team. Layers > 'Team map layer' hides it. Export / import. Tray > Multiplayer
> 'Export team layer (this map / all maps)' writes its own file, e.g. customs_team_(room id).json;
your own map data export (share pack) is separate and unchanged. 'Import a team layer file' adds
items the room does not have and newer versions of ones it has (never replaces a newer edit), after
a backup and a question.

## 7b. Options (advanced)
(Private builds only: the public build has no Options (advanced) menu.)
Clear screenshots... Tray > Options (advanced) > Clear screenshots... shows how many images and how
many MB are in the Tarkov screenshot folder ([tarkov] screenshots in the ini) and, after you
confirm, sends them to the Recycle Bin. Only .png / .jpg files directly in that folder; never a
drive root or system folder. If raid backups are on and pins or a route are open, they are backed up first with their
screenshots. It waits (refuses) while a recap is being made. There is no button on the map for it on
purpose.

Quest lines (stub): data\quests\quest_lines.json, [quests] lines_source=none; nothing is downloaded
yet.

## 8. Files

```
MiniMapQuest.ini         All settings
pins\                    Pins, tracks, party.txt, pin backups
data\quests\             Quest files (PvE / PvP / Seasonal), locations, quest_lines.json
tracks\                  Saved tracks (CSV + PNG)
pin_backups\             Optional raid backups (off by default; configurable with [pins] backup_dir)
data\team\               Team map layer per room (shared edits)
maps\                    Map images and data (downloaded on first run, see MAPDATA.md)
docs\                    Changelogs and this guide
MiniMapQuest.log         Log (Tray > Open log)
```

## 9. Data sources and credits
The map data is built from tarkov.dev's public data and the sources it names. Map art of ten maps: Shebuka and the contributors of
github.com/the-hideout/tarkov-dev-svg-maps, CC BY-NC-SA 4.0 (non-commercial, share-alike). The Lab and The Labyrinth art, and the
quest lists: licence unknown, included in good faith. Map definitions: the-hideout/tarkov-dev, MIT. Loot, spawn and extract data:
tarkov.dev including Single Player Tarkov (SPT), CC BY-NC-SA 4.0. Personal, non-commercial use only. Full credits and licences:
THIRD_PARTY_NOTICES.md and MAPDATA_LICENSE.txt (inside the map-data pack). Mini Map Quest is an unofficial fan tool and is not affiliated with or
endorsed by Battlestate Games. Escape from Tarkov is a trademark of Battlestate Games Limited.

Basic loot locations: container positions and loose-loot spawn points from tarkov.dev's public data (https://tarkov.dev); the loose-loot spawn points (the High Value Loose Loot, Loose Loot and Key spawn markers) originate from Single Player Tarkov (SPT) server data, which tarkov.dev's data manager downloads, CC BY-NC-SA 4.0 (https://creativecommons.org/licenses/by-nc-sa/4.0/). Per-item lists and spawn chances were removed. Spots you add yourself need no credit.

