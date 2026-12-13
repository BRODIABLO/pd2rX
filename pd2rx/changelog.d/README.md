# pd2rX player changelog fragments

One file per PR that changes the game for the player: `<diablo issue>-<slug>.md`, for example
`866-example-change.md` (lower case, digits and hyphens; the issue is the BRODIABLO/Diablo one).

The file holds one plain player-facing sentence under about 100 characters, as a bullet. An optional
`#### <Category>` heading above it groups it (`Bug Fixes`, `Skills`, `Items`, ...). This is the format PD2R's own
`changelog.d/` fragments use.

```
#### Bug Fixes

- Blaze gives Phasing while active: walk through monsters.
```

Never edit PD2R's root `changelog.d/` or `CHANGELOG.md`, or `pd2rx/pd2rXChangelog.md`. When the PR merges, the
`fold-changelog` job of `pd2rx-ci` folds the fragment into `pd2rx/pd2rXChangelog.md` under `## Unreleased` and deletes it.
`pd2rx-ci` refuses a customization PR without a new fragment; see `pd2rx/README.md`. A PR the player cannot notice
(a refactor) adds no fragment: put a `Changelog: none` trailer line in one of its commits instead.
