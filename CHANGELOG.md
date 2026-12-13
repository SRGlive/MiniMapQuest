# Changelog

## 0.7.0 - first open-source release (unreleased draft)
- Tarkov Screenshots folder: the first run asks with three choices (OneDrive Documents, local Documents, or Browse). The choice is saved (`[tarkov] screenshots`, `screenshots_mode`, `screenshots_set`) and is asked again only if that folder is missing. Tray > Set Tarkov Screenshots folder changes it later. A saved custom folder that exists is left alone.
- If Mini Map Quest itself is inside a OneDrive folder, settings, pins, team data and the log are stored under the local MiniMapQuest folder (a one-time notice). Maps and quest data still load from the program folder.
- Toolbar menus (Map Control, Multiplayer, Loot, POI, Spawns, Markers, Map, and the rest) open just above the bottom bar, lined up with their button, instead of at the top of the window.
- Open-source (MIT). Source, build scripts and CI are public; releases are built by GitHub Actions and signed through SignPath Foundation.
- Map data is no longer bundled: on first run MMQ asks, then downloads the community map-data pack (about 320 MB) over HTTPS, verifies its SHA-256 and unpacks it next to the exe (`--download-data` repeats it).
- First-run privacy notice with a switch to turn multiplayer off for good; Multiplayer menu > "Allow multiplayer (uses the network)".
- Removed from this build: the global low-level mouse hook and the PowerShell-based Raid recap add-on. "Clear pins" no longer also recycles the Tarkov screenshots by default.
- Help window: signing, first-run, privacy and uninstall sections.
- Map Control (bottom bar, one button): Numpad (default, unchanged), Laptop arrow keys, or Custom. Only the selected scheme is active. Laptop pan/zoom/floor timing is a little slower. Custom keys are captured in the panel and saved in `[custom]`; `[controls] scheme` remembers the choice (`numpad` by default). The same panel toggles the mini HUD, in-game map and sync zoom.
- The Map Control panel and the help text note that MMQ does not press the screenshot key: that would send input into Tarkov.
- Multiplayer opens a dark in-window panel (red border) instead of a light system menu. Allow multiplayer no longer shares a command id with the team layer.
- Markers (bottom bar and tray) chooses Tracks (default), Pins, or Off. Tracks and Pins both read screenshot positions; Off pauses that. There is no separate Shots switch and no `[pins] shots` key.
- Pins default to a smaller layer size (`[layer_styles] pins_size` 0.65) when that key is missing. An existing size is kept.
- OBS mode is on unless `[overlay] obs_mode=0` is already set. The mini HUD opacity menu is gone; opacity stays an ini setting for when OBS mode is off.
- The main map and the mini HUD both draw pins and the route. The mini route uses a thinner stroke. On multi-floor maps each pin is labelled `G`, `2F`, `3F` or `U`, and the route (yours and a friend's) is tagged where the floor changes.
- Removed the gunfire audio meter, gunfight cones and history, the mouse-hook fallback, and directional ticks on the route.
- A full empty multiplayer trace no longer wipes a friend's route. Clear multiplayer markers / routes drops local trails, positions and pings and publishes `clear` (not retained) so the room drops yours. A new raid does the same.
- Right-click Ping here brings the map window forward before the menu opens, so the click is not thrown away.
- The Getting started window opens on every launch. Tick "Don't show this on startup" to stop that (`[help] skip_startup=1`). The ? button next to minimise still opens it.

Earlier versions (0.1 - 0.6.7) were private builds and are not part of this repository's history.
