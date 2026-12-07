# Contributing

Small, focused pull requests are welcome. By contributing you agree your contribution is licensed under the MIT licence of this project.

- Every pull request is reviewed by the maintainer before merging; nothing is pushed straight to `main`.
- Do not add third-party code, binaries or game assets. The project must stay 100% OSI-licensed source (see THIRD_PARTY_NOTICES.md); map data is never committed (docs/MAPDATA.md).
- No features that read or write the game's memory, inject code or input into the game, or bypass security measures. Such changes will be declined.
- Build: see docs/BUILDING.md. CI runs `tools/audit.py` on every push.
- Changes to `.github/`, `.signpath/` and `src/build.sh` affect what gets signed and get extra scrutiny.
