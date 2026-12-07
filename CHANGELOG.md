# Changelog

## 0.7.0 - first open-source release (unreleased draft)
- Open-source (MIT). Source, build scripts and CI are public; releases are built by GitHub Actions and signed through SignPath Foundation.
- Map data is no longer bundled: on first run MMQ asks, then downloads the community map-data pack (about 320 MB) over HTTPS, verifies its SHA-256 and unpacks it next to the exe (`--download-data` repeats it).
- First-run privacy notice with a switch to turn multiplayer off for good; Multiplayer menu > "Allow multiplayer (uses the network)".
- Removed from this build: the global low-level mouse hook and the PowerShell-based Raid recap add-on. "Clear pins" no longer also recycles the Tarkov screenshots by default.
- Help window: signing, first-run, privacy and uninstall sections.

Earlier versions (0.1 - 0.6.7) were private builds and are not part of this repository's history.
