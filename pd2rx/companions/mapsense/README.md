# MapSense

`d2rl-ruffneckk-mapsense.dll` is MapSense 2.3.1 (RuffnecKk, MIT), installed as `zz-d2rl-ruffneckk-mapsense.dll` through
`companions/manifest.json` `project_files`. Its map generator, settings, sprites and notices are companion entries there.

- Source: BRODIABLO/Diablo `plugin-dev/mapsense/experiments/loader-142-20261222/mapsense`, built with
  `plugin-dev/mapsense/build.ps1` on PluginSDK 0.6.0.
- SHA-256 `3224d58b0a99f2e55c5802313800686a5aa3985fb3069b96a3cb933a12cf6523`, 5324288 bytes.
- Change since the Suite build at `962fe09b` (BRODIABLO/Diablo#1284): on D2RLoader 1.4.2 it follows the loot filter's
  automap hook through both loader jumps, and the filter's way back to the game through one.

Replace the DLL only with a rebuild from that source, and update the hash above and in `tools/tests/test_no_game_files.py`.
