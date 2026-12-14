# Security policy

Mini Map Quest runs as a normal (non-admin) user program, opens no listening ports, and only makes outbound HTTPS
connections (map-data download, a quest refresh you click, optional multiplayer; see [PRIVACY.md](PRIVACY.md)).

Report a vulnerability or a suspected false-positive/"malware" classification through a private
[GitHub security advisory](../../security/advisories/new) on this repository. Please do not open a public issue for
a vulnerability. Fixes are released as a new version; signed releases come only from the CI workflow
(see "Code signing policy" in the [README](README.md)).
