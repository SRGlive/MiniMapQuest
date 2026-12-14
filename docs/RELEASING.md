# Releasing and signing

1. Update the version everywhere (`src/part1.cpp` MMQ_VER, `src/MiniMapQuest.rc`, `src/MiniMapQuest.manifest`, `.signpath/artifact-configuration.xml`, `CHANGELOG.md`); `python tools/check_version.py`.
2. Merge to `main` through a reviewed pull request. CI (`build.yml`) must be green.
3. Tag: `git tag v0.7.0 && git push origin v0.7.0`. `release.yml` then, on GitHub-hosted runners only:
   build -> audit -> upload the unsigned artifact -> (when SignPath is configured) submit a signing request and wait for a manual **approval** in SignPath ->
   package the **signed** exe into the zip -> create a GitHub Release with the zip and its SHA-256.
4. Until SignPath is configured the workflow publishes an **unsigned** release (this is also the "already released" step SignPath's application needs).
5. The map-data pack (`mapdata` release of the data-only repository SRGlive/MiniMapQuest-mapdata) is separate and only needs re-publishing when the data changes (see docs/MAPDATA.md).

Signing configuration lives in SignPath (project, signing policy "release-signing" with manual approval, artifact configuration from `.signpath/`) and in the repository
**variables** `SIGNPATH_ORGANIZATION_ID`, `SIGNPATH_PROJECT_SLUG`, `SIGNPATH_SIGNING_POLICY_SLUG` and the **secret** `SIGNPATH_API_TOKEN`. Never sign a build made anywhere else.
