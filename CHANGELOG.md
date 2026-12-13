# Changelog

## 0.7.0 - first open-source release (unreleased draft)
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
- The main map and the mini HUD both draw pins and the route. The mini route uses a thinner stroke. On multi-floor maps each pin, each friend's marker and the newest point of your route are labelled with the player name and a compact floor suffix (`Player1 -g`, `Player1 -2f`, `Player1 -u`). The name is `[share] name=` (or You). Earlier floor changes along a route stay short (`g`, `2f`, `u`). A map with no floor plans shows the name only.
- Removed the gunfire audio meter, gunfight cones and history, the mouse-hook fallback, and directional ticks on the route.
- A full empty multiplayer trace no longer wipes a friend's route. Clear multiplayer markers / routes drops local trails, positions and pings and publishes `clear` (not retained) so the room drops yours. A new raid does the same.
- Right-click Ping here brings the map window forward before the menu opens, so the click is not thrown away.
- The Getting started window opens on every launch. Tick "Don't show this on startup" to stop that (`[help] skip_startup=1`). The ? button next to minimise still opens it.
- Mini HUD controls sit inside the map shape: zoom in and out, pan, and a snap-lock button. The lock is lit while hard snap is on. Pan pauses it so you can look around. A new screenshot snaps both maps back only when your position actually changed (more than 0.25 on x, y or z). Standing still, for example an automatic screenshot while you look around the map, leaves a paused snap paused. Panning the main map no longer pauses the mini map. Switching Markers between Tracks and Pins keeps the last known position.
- Quick Locate is in the Layers panel (`[mini] quick_locate`, `quick_locate_cat`, `quick_locate_route`). Pick a loot category or Teammate. The QL button on the mini map highlights the nearest container of that category (current floor first), then the next, then clears it. A ring, a short distance label and an optional dashed route are drawn on the mini map and the main map. Teammate mode marks a buddy who has a position on this map with an X, a compact distance (`142 m NE`) and a small glow on the mini-map edge in their direction. The same route checkbox draws the dashed line.

Earlier versions (0.1 - 0.6.7) were private builds and are not part of this repository's history.
