# Changelog

## 0.9.7
- Find Loot is coming soon; the button is there, but the search is disabled in this version.
- Num Lock indicator: The Numpad Lock button at the top turns red when the keyboard's Num Lock is off. Hover over it for a reminder to turn Num Lock on. The button returns to normal when Num Lock is on.
- Bigger, separate minimap markers: Quest highlights and Extracts now start at 150% on a fresh install, and quest markers are no longer shrunk on the minimap. Open Lyr (Layers) and uncheck Match main map to set minimap-only sizes for each layer, or use Minimap scale to change all minimap markers at once. You can also adjust indicator size, glow strength, and edge glow width, or turn the edge glow off.
- Rectangle minimap: Right-click the mini HUD and choose Shape > Rectangle, or use Map Control. Drag any edge or corner to change its width and height independently, swap width and height, or place it as a wide strip along the bottom of the screen. Its size is saved.
- Extracts for each game mode: Extracts and their requirements are updated from tarkov.dev as of December 31, 2026, separately for PvP, PvE, and PvP Seasonal. The Extracts menu follows your Tarkov log automatically, or you can choose a game mode yourself. Lighthouse now includes Road to Reserve V-Ex in PvP and PvE, and UN Road to Reserve V-Ex in PvP Seasonal.
- Raid backups off by default: Mini Map Quest no longer copies screenshots or saves raid backups unless you turn on Save raid backups (copies screenshots + tracks; uses disk space) in Map Control, Markers, or Tray > Raid saves. Turning it on sets a 50 GB limit, and the oldest raid backups are permanently deleted when needed. While backups are on, the app also keeps at least 10 GB or 5% of the backup drive free, whichever is larger. If it can't free enough space, it skips the backup and shows a silent notice.
- Clearer quest list: Quests with the same name now show their level or map to help tell them apart, and quests no longer listed on tarkov.dev are marked instead of being removed. Unnecessary PvE and PvP zone suffixes are removed from quest names.
- Merged off-screen indicators: Each off-screen extract, Go To point, quest, ping, or Find and SOS result now gets one combined arrow and distance pill on the edge of the minimap, pointing in the exact direction of the target.
- Easier-to-read colors: Green is reserved for extracts. Quest markers and squad pings that would have been green now use other colors, such as violet.
- Routes on the main map are thinner and their points are smaller, so they cover less of the map. Destination rings are bigger.
- Map points are updated to match tarkov.dev: three removed BTR stops are gone from Woods, the unused Factory emergency exit marker is gone from Customs, and the Customs Old Gas Station (Scav) extract has moved.
- Settings saved by earlier versions keep their existing values. If you keep your MiniMapQuest.ini from 0.9.5 and it has raid backups turned on, backups stay on until you uncheck Save raid backups. Existing backups are kept when you turn them off. Saved marker sizes also stay as they are; you can enlarge them in Lyr.
- The main window can now be resized from every edge and corner, including the bottom-right grip, while the mini HUD is open. The top-right exit button remains clickable.
- Off-screen indicators now stay in the correct direction when the minimap rotates in Compass mode, and targets already visible on the rotated minimap no longer get an extra edge indicator.
- The rectangular minimap now fills its corners when rotating, and long titles are shortened to fit.
- The Layers panel no longer cuts off content above its header while scrolling, and the raid backup checkbox fits in narrower menus.
- Quest updates now go directly to tarkov.dev's JSON service, replacing the retired GraphQL API, and recognize the Icebreaker map.
- Work Smarter now points to Customs only. Temporary Season 2 quests are no longer removed just because several official quests share the same name.
- Changing maps or game modes keeps your own edits to map extracts. Resetting a map to its stock data also restores the updated extracts.

## 0.9.5
- Compass minimap: North-Up or Compass. Compass rotates the minimap so the facing direction is up, and labels and controls stay upright. New screenshots update the heading in both Tracks and Pins modes.
- Off-screen targets show an outer-edge glow and a distance pill. Extracts pinned by clicking the map use the same pills.
- Click extracts to track up to three, or select them in the Extracts menu. Go To marks any spot and shows direction and distance.
- Mark on map pins several quests. Pins stay across raids and restarts, and can be shown on the minimap.
- SOS quick-find for food, water, and health. Find or Ctrl+F searches loot categories, item names, and BTR stops.
- Season 2 padlocks are small gold icons, toggled from POI or Layers. The POI counter matches the POI menu, and the Padlocks row does not show an info-card hint.
- Planned routes stay saved after raids and restarts, and sync with the squad when connected.
- Quests opens and closes the Quest Manager. Esc closes open bottom-bar menus, including POI and Layers, before clearing Quick Locate.
- Full Screen restores the previous window size. If the mini HUD was open, it returns after leaving Full Screen. Numpad Lock turns off numpad and laptop map keys.
- Raid auto-save, save folder, and storage limits for screenshots and saved raids.
- Mouse-wheel zoom stays on the point under the cursor, and the zoomed map can be dragged. Toolbar buttons stay put when the zoom label changes. Quest Manager help text is no longer cut off.
- Window moves between monitors, including mixed display scaling, stay on the destination monitor. Popup menus hit-test the drawn rows.

## Unreleased
- Multi-monitor window placement: Win+Shift+Arrow keeps the map on the destination monitor. Full screen re-fits to that monitor instead of snapping back. Windowed moves and snaps keep the new position and size.
- Popup menus on ultrawide and mixed-DPI monitors: menu layout now uses the same physical toolbar positions as hit-testing, so clicks land on the drawn rows. The process also declares Per-Monitor V2 DPI awareness in the manifest.
- The Custom size checkbox is gone. The top bar has one Full Screen toggle: on fills the monitor, off is a resizable window whose size and position are saved. Map Control and the tray use the same toggle.
- Top-bar buttons share one height, gap and vertical centre: Numpad Lock, Mini, ?, minimise, Full Screen, exit.
- Numpad Lock (top bar, Map Control and tray) disables numpad and laptop map keys together. Default is unlocked. Saved in `[controls] numpad_lock`.
- Raid saves: Markers > Save every raid (on by default) and Open save location. Clear save location and Clear Tarkov screenshot folder need two clicks while the Markers menu stays open; items go to the Recycle Bin. Tray > Raid saves shows the folder size, can set, open or reset the folder (`[pins] backup_dir`, default `pin_backups`), toggle automatic saves (`[pins] auto_save_raid`), and set a size limit of Off, 5 GB, 10 GB or 20 GB (`[pins] backup_limit_gb`). Choosing a limit opens a type-to-confirm dialog: type AUTO DELETE to recycle the oldest raid folders when over the cap (`[pins] backup_limit_autodelete=1`), or Warn Only.
- Find (bottom-right of the bottom bar, or Ctrl+F while Mini Map Quest is focused) opens a loot search with category chips, including BTR, and a text box for item slang. The nearest match is ringed; if it is off the mini-map, an amber edge or corner glow and a gold arrow point to it. Esc or Clear closes or resets the search.
- Mini-map off-screen glow uses 8 directions: N/E/S/W on the matching edge, NE/SE/SW/NW on the matching corner.
- Extracts menu: All / PMC only / Scav only / Transit only (`[poi] extract_filter`), multi-select checkboxes, Only show selected extracts, and Clear selected. Filter and checkbox clicks keep the menu open. Esc, an outside click, or Extract again closes it.
- Quests and Find sit on the bottom-right of the bottom bar. The Find panel opens above the Find button.
- Bottom-bar hover tips sit well above the bar and hide while a popup menu is open. Bottom-bar menus keep a clear gap above the bar.
- Win+Shift+Arrow across monitors with different DPI follows the suggested monitor rect instead of snapping back.

## 0.9.3
- Map extracts updated from tarkov.dev (json.tarkov.dev map data, 2026-12-26): the new Season 2 extracts and transits are on the maps.
  - Customs: UN Dorms V-Ex (PMC).
  - Woods: Village Ford (PMC), Abandoned UN Post, UN Bridge V-Ex (PMC); transits: two Transit to End of the Line points.
  - Lighthouse: Passage to Shoreline, UN Road to Reserve V-Ex (PMC).
  - Shoreline: UN Road to North V-Ex (PMC).
  - Interchange: Power plant transformer (Scav), Exit to Railway (PMC), Roadside Pipeline, UN Power Station V-Ex (PMC).
  - Streets of Tarkov: UN Primorsky V-Ex (PMC). tarkov.dev also lists a shared Sewer River extract at the same spot as the existing Sewer River (PMC); it is not drawn twice.
  - Ground Zero: UN Police Cordon V-Ex (PMC), Meat Truck Hatch.
  - The new points are in the map-data pack (maps\<map>.poi.txt) and also built into the program, so they show with an older map-data pack and when your own POI file (data\poi\<map>.json) replaces poi.txt. A point that is already on the map is not added twice.
  - Locked doors: tarkov.dev removed some locked trunks (Lighthouse, Shoreline, Streets of Tarkov, Ground Zero). Trunks are not part of the Locked doors layer, so the locked doors on the maps are unchanged.
  - End of the Line: tarkov.dev now lists 2 extracts, 1 transit and 1 locked door for it, but tarkov.dev has no map image or map definition for End of the Line yet, so it is not a map in Mini Map Quest.
- Included from 0.9.2: Loot by floor, Extracts (exits + transits) and Locked doors ON by default on a fresh install.
- Included from 0.9.2: 10 temporary Season 2 quests (4 Peacekeeper UNTAR Control in PvP Seasonal, 6 Jaeger The Guiding Hand in PvE, PvP and PvP Seasonal), removed or linked automatically by name when the official tarkov.dev quest arrives. We are still waiting on official Season 2 quest data from tarkov.dev.

## 0.9.2
- Defaults: Loot by floor, Extracts (exits + transits) and Locked doors are now ON by default on a fresh install and when the ini has no value for them (MiniMapQuest.ini [floors] loot_by_floor=1, [poi] mask=75). A value already saved in the ini is kept, and all three can still be switched off.
- Temporary Season 2 quests: 10 Season 2 quests that tarkov.dev has not published yet are built in and marked as temporary (ids temp_s2_...): the 4 Peacekeeper UNTAR Control quests in the PvP Seasonal tab, and the 6 Jaeger The Guiding Hand quests in the PvE, PvP and PvP Seasonal tabs. Each has its trader, objectives and a note saying it is temporary.
  - The Guiding Hand - Failed Retreat (Reserve) and The Guiding Hand - Trails (Lighthouse, Woods, Customs) show approximate spots on the map (transit points and barracks doors).
  - When a quest with the same name arrives from tarkov.dev (Update quests) or is already in the quest files, the temporary one is skipped or linked to it, so there are no duplicates. Name matching ignores case, punctuation and the "[UNTAR Control]" tag.
  - A temporary quest you delete stays deleted.
- UNTAR Spawns: new layer showing the Season 2 (UNTAR Control) UNTAR spawn points from tarkov.dev (categories season02untar, season02untarqrf, season02untarsniper, season02untarsecurity).
  - Turn it on or off with Spawns > UNTAR Spawns, or Layers > UNTAR Spawns (on by default, saved in MiniMapQuest.ini [layer_styles] untar_on; size and colour can be changed there like the other layers). Spawns > All / None also switch it.
  - Markers are UN blue (#009EDB) with a white outline and a letter badge, and each type has its own shape: P = UNTAR Patrol (circle), Q = UNTAR QRF (diamond), S = UNTAR Sniper (triangle), G = UNTAR Security (square).
  - Hover a marker to see its type and zone, for example "UNTAR QRF - Dormitory". When zoomed in (4x or more) the type is written next to the marker.
  - Shown on the main map and the mini map. Customs, Woods, Lighthouse, Shoreline, Interchange, Streets of Tarkov and Ground Zero (the Ground Zero 21+ spawns are shown on Ground Zero).
  - The points are built into the program, so they show with any map-data pack, and they are kept separate from maps\<map>.poi.txt, so your own POI file (data\poi\<map>.json) does not hide them.
  - Update loot from tarkov.dev also reads the UNTAR spawn categories from the same tarkov.dev map data and saves them in data\untar\<map>.untar.txt, so later changes on tarkov.dev arrive with the next loot update. A maps\<map>.untar.txt file in the map data is used if present and no tarkov.dev copy exists.

## 0.9.1
- Custom zones: right-click the map > Draw Zone (Polygon)... or Draw Zone (Circle)... to draw and label areas such as UNTAR control points, new landmine fields and caution zones.
  - Polygon: click the corners; double-click or Enter finishes (3 or more corners), Backspace removes the last corner, Esc or a right-click cancels. A hint bar shows the controls while drawing.
  - Circle: click the centre, then click the edge, or press at the centre, drag out and release. Esc or a right-click cancels.
  - Save / edit dialog: Label, Style (UNTAR (Blue), Landmines (Red) with a hatched warning border, Caution (Yellow) with a dashed border, Custom (Green), Custom (Purple)), Floor (All floors, Ground or any floor of the map) and fill Opacity (10-80%, default 35%).
  - Zones are stored in real map coordinates, so they stay in place at every zoom, and they are drawn under the markers on the main map and the mini map.
  - Right-click inside a zone > Edit Zone... or Delete Zone... (asks first). A marker under the cursor still gets its own edit menu.
  - Layers panel > Custom zones (drawn) shows or hides all zones (on by default, saved in MiniMapQuest.ini [layer_styles] zones_on).
  - Zones are saved per map in data\zones\<map>.json and are included in Back up map data, Save map data As and Export share pack. Reset map data to stock also removes that map's zones after the backup.

## 0.89
- First public release of this line (0.7.7 and 0.8.0 were internal builds). Includes everything listed below plus:
- Credits: the loot credit line now says "High Value Loose Loot" to match the app. LICENSE copyright line now names the author as SRGlive.
- Map data: the map-data pack ships the Zmeisky 5 floor heights and the two transparent Streets 4th-floor zoom-6 tiles.

Changes since 0.7.7:
- Menu fixes: Map Control is two columns (settings left, Map list right) and is much shorter; the Control button size / position / offset X / offset Y / Reset and Menu size rows are drawn again; the italic screenshot note sits below the rows instead of on top of the map list. The Extract menu widens to fit long extract names. The menu selftest now covers Extract and checks drawn rows, label widths and footer-note positions.
- Track fix: a map that only has a recorded track (no pins file) is now auto-cleared on a new raid like maps with pins; track files now record the raid they belong to (older track files without it still load).
- Streets of Tarkov: Zmeisky 5 has its own floor heights (ground below 4.5, 2nd 4.5-7.5, 3rd 7.5-10.5, 4th 10.5-13.5, 5th from 13.5), so its upper floors no longer read as 2nd/3rd.
- The gold-diamond "Valuables" loot layer is now shown as "High Value Loose Loot" (layer list, hover labels, info strip, loot edit category list). The map-data key stays "valuable"; the "Loose loot type" filter's "Valuables" item type is unchanged. The Loot menu columns are a bit wider so the new name fits.
- Floor data and zoom-6 tile fixes: updated floor bands for Streets of Tarkov (Pinewood Hotel) and Customs (Warehouse 17, 3-Story Dorms), plus 55 missing zoom-6 floor plan tiles for Customs (Crackhouse, Warehouse 17) and Reserve.
- Quest updates: prerequisite inference, furthest-done per-trader catch-up, Read past logs Apply button fix, and a double-confirmed Reset progress button (with automatic backup) on the Quests window.
- Mini map mouse release: added an invisible click-catcher behind the mini map so clicking outside absorbs the click and exits release mode without firing or passing clicks to Tarkov.
- Mini map controls: enabled by default at 130% size on fresh installs, added a "Loot by floor" toggle button next to the floor selector on the mini map, and kept scroll-wheel zoom synced smoothly.
- Mini map stability: paused periodic re-topmost while popup menus are open so right-click menus stay on top, and prevented double-clicking during mouse release from hiding the mini map.
- Getting Started: added a yellow-highlighted note explaining why automatic screenshots are not built in (anti-cheat safety) and recommending keyboard/mouse software (such as iCUE) or a manual screenshot hotkey.

## 0.7.7
- Item prices removed everywhere (map pack, app, docs, release zips).
- Notices and licences: LICENSE and THIRD_PARTY_NOTICES.md ship in every release zip; MAPDATA_LICENSE.txt ships with the map data; Help links the credits.
- Loot stripped to basics: location, simple name, category and floor.
- Loot Edit section: add, edit, move, rename, change category or floor, delete loot spots; stored as an override in data\lootedits, with Export / Import and Reset loot edits.
- Loose-loot type tags: each loose-loot spot can be tagged Provisions (food & water), Tech, Valuables, Medical, Weapon parts, Ammo, Keys, Barter or Other. The Type dropdown sits under the category in the loot Add / Edit dialog. The Loot menu has a "Loose loot type" filter with counts. Tags are pre-filled from tarkov.dev loot categories (only the type is stored, in maps\<map>.loottypes.txt) and travel with the override file, Export / Import, .mmqloot files and team sync.
- Loot sync: live team-layer sync, automatic catch-up when you connect, and the .mmqloot backup / sync file for offline friends.
- Map data: download on first run, Import map data from zip, Export map data to zip.
- Menu fix: toolbar menus open just above the bottom bar and scroll when taller than the space above it.
- Update loot from tarkov.dev (Loot menu and tray): downloads the loot spots for your installed maps from tarkov.dev's public JSON API (json.tarkov.dev; tarkov.dev retired its GraphQL API, so api.tarkov.dev is no longer used for loot) when you click it, with a progress window (about 4 MB; maps, container names, item categories, key names). It is converted on your PC into the same basic format as the map-data pack (containers and loose loot with location, simple name, category, floor and one loose-loot type; valuable spots are the ones that can hold valuables, no prices used) and kept in data\tarkovdev, read instead of the pack's loot; your loot edits and type tags still apply on top. Prices are never kept: tarkov.dev's item file lists them, MMQ reads only id, type and category ids and discards the rest as it reads. HTTPS only, tarkov.dev hosts only, no redirects, size cap; the game mode is regular unless [lootdata] mode says pve or pvp-season. If tarkov.dev does not answer, MMQ shows the reason and offers the map-data pack (download, MMQ restarts) or Load from file; nothing is changed. Tray > Use map-data pack loot again switches back (the tarkov.dev copy is kept in data\tarkovdev\previous). Credited to tarkov.dev in Help, THIRD_PARTY_NOTICES.md and MAPDATA_LICENSE.txt; the SPT CC BY-NC-SA 4.0 note still applies. `--lootapi-selftest <outdir> [saved-answer-folder] [live|real]` tests it with saved answers (tools/make_lootapi_fixture.py); `--mapdata-download-selftest <outdir>` tests the map-data pack download headless.

## 0.7.0 - first open-source release (unreleased draft)
- Item value figures (the market numbers that used to sit in loot info cards) are gone completely: nothing in the map pack, the app, the docs or the release zips carries them any more.
- Loot data stripped to basics: location, simple name, category and floor. Per-item lists and spawn chances are gone; every loot menu, filter, floor and hover still works.
- Loot menu > Add loot found: click the map, type what you found, pick a category; it is saved on the current floor. Right-click a spot to edit, move, rename, change category or floor, or delete it. Edits are stored as a small override (data\lootedits\<map>.json) merged over the shipped loot, so pack updates still flow through. Reset loot edits brings the shipped loot back (a copy is kept in data_backups). Export map data to zip includes your loot edits; Import merges them.
- Multiplayer: in a room, loot you add, edit or delete syncs live through the team layer (author shown, last edit wins). When you connect, MMQ also catches up automatically: it asks each friend for the loot edits they made since your last sync with them and merges them (same spot found twice is matched, the newest edit wins, new spots are ringed until the next sync, a short "Synced N loot spots from <name>" toast). Only newer edits are sent. Loot menu > Share my loot edits to team pushes solo spots into the team layer.
- Loot menu > Back up loot layer... saves your loot edits (and the team loot layer while in a room) to one small .mmqloot file with author and time; Sync with friend's loot... merges a friend's file the same way. This works offline, for friends who never share a room.
- Tarkov Screenshots folder: when `[tarkov] screenshots` is empty or not a real folder, a dark setup window asks you to browse to it. Skip leaves capture idle until the next launch. The same window notes that screenshots are taken manually or with a keyboard macro in your own device software (Corsair iCUE, Asus Armoury Crate, Alienware Command Center, or any keyboard macro software). Tray > Set Tarkov Screenshots folder opens the folder picker directly.
- The main map opens full screen. Map Control and the tray have Custom window size (off by default, `[overlay] custom_size`) for a resizable window. The corner buttons are Mini (yellow), ?, minimise, and exit.
- Bottom bar: Loot, POI, Spawns, Layers, Map Control (includes the map list and custom window size), Zoom, Markers (includes Clear pins, Clear track, and Clear multiplayer pins), Quests, then Multiplayer. Clear multiplayer pins drops remote teammate pins only.
- Toolbar menus open just above the bottom bar and scroll inside the space above it when they are taller than that space.
- Quest manager: Update quests (also on the tray) checks tarkov.dev only when you click it. The check runs in the background. New and changed quests are merged into data\quests; completed quests, ticked objectives, notes and hand-typed quests stay. api.tarkov.dev is tried first; if that GraphQL endpoint is unavailable, the same public lists are read from json.tarkov.dev. The last check is stored in [quests] last_refresh.
- Map-data credits and licence notices rewritten: map art of ten maps credited to Shebuka and the tarkov.dev-svg-maps contributors (CC BY-NC-SA 4.0, changes noted); The Lab / The Labyrinth art and the quest lists marked licence unknown; loot/spawn data credited to SPT (CC BY-NC-SA 4.0); MIT text for maps.json; the same notice ships in every map-data zip (tools/mapdata_notice.txt -> MAPDATA_LICENSE.txt).
- Open-source (MIT). Source, build scripts and CI are public; releases are built by GitHub Actions and signed through SignPath Foundation.
- Map data is no longer bundled in the small release zip: on first run MMQ asks - Download the community map-data pack (about 320 MB, from the public data-only repository SRGlive/MiniMapQuest-mapdata) over HTTPS, SHA-256 verified, or Load from file... (a MiniMapQuest-mapdata.zip someone shared). `--download-data` repeats it. A full release zip with the maps included is also built (tools/package_release.py --with-mapdata).
- Tray menu: Import map data from zip... (re-import / update) and Export map data to zip... (stock maps only, no personal files). Zips are validated before unpacking (layout, file types, no path tricks, CRC-32); MMQ now unpacks with its own code instead of Windows tar.exe. `--mapdata-selftest` covers the round trip and hostile zips.
- First-run privacy notice with a switch to turn multiplayer off for good; Multiplayer menu > "Allow multiplayer (uses the network)".
- Removed from this build: the global low-level mouse hook and the PowerShell-based Raid recap add-on. "Clear pins" no longer also recycles the Tarkov screenshots by default.
- Help window: signing, first-run, privacy and uninstall sections.
- Map Control (bottom bar, one button): Numpad (default, unchanged), Laptop arrow keys, or Custom. Only the selected scheme is active. Laptop pan/zoom/floor timing is a little slower. Custom keys are captured in the panel and saved in `[custom]`; `[controls] scheme` remembers the choice (`numpad` by default). The same panel toggles the mini HUD, in-game map and sync zoom.
- The Map Control panel and the help text note that MMQ does not press the screenshot key: that would send input into Tarkov.
- Multiplayer opens a dark in-window panel (red border) instead of a light system menu. Allow multiplayer no longer shares a command id with the team layer.
- Markers (bottom bar and tray) chooses Tracks (default), Pins, or Off. Tracks and Pins both read screenshot positions; Off pauses that. There is no separate Shots switch and no `[pins] shots` key.
- Pins default to a smaller layer size (`[layer_styles] pins_size` 0.65) when that key is missing. An existing size is kept.
- OBS mode is on unless `[overlay] obs_mode=0` is already set. The mini HUD opacity menu is gone; opacity stays an ini setting for when OBS mode is off.
- The main map and the mini HUD both draw pins and the route. The mini route uses a thinner stroke. On multi-floor maps each pin, each friend's marker and the newest point of your route are labelled with the player name and a compact floor suffix (`Player1 -g`, `Player1 -2f`, `Player1 -u`). The name is `[share] name=` (or You). Earlier floor changes along a route stay short (`g`, `2f`, `u`). A map with no floor plans shows the name only.
- Removed the gunfire audio meter, gunfight cones and history, the mouse-hook fallback, and directional ticks on the route.
- A full empty multiplayer trace no longer wipes a friend's route. Clear multiplayer markers / routes drops local trails, positions and pings and publishes `clear` (not retained) so the room drops yours. A new raid does the same.
- Right-click Ping here brings the map window forward before the menu opens, so the click is not thrown away.
- The Getting started window opens on every launch. Tick "Don't show this on startup" to stop that (`[help] skip_startup=1`). The ? button next to minimise still opens it.
- Mini HUD controls sit inside the map shape: zoom in and out, pan, and a snap-lock button. The lock is lit while hard snap is on. Pan pauses it so you can look around. A new screenshot snaps both maps back only when your position actually changed (more than 0.25 on x, y or z). Standing still, for example an automatic screenshot while you look around the map, leaves a paused snap paused. Panning the main map no longer pauses the mini map. Switching Markers between Tracks and Pins keeps the last known position.
- Quick Locate is in the Layers panel (`[mini] quick_locate`, `quick_locate_cat`, `quick_locate_route`). Pick a loot category or Teammate. The QL button on the mini map highlights the nearest container of that category (current floor first), then the next, then clears it. A ring, a short distance label and an optional dashed route are drawn on the mini map and the main map. Teammate mode marks a buddy who has a position on this map with an X, a compact distance (`142 m NE`) and a small glow on the mini-map edge in their direction. The same route checkbox draws the dashed line.

Earlier versions (0.1 - 0.6.7) were private builds and are not part of this repository's history.
