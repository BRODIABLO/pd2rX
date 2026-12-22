# Auto Pickup

`d2rl-ruffneckk-auto-pickup.dll` picks up selected items and gold while walking or after a cast, routes potions to
belt columns, and opens chests, rocks and weapon and armor racks within 4 units, while standing or walking (Auto
Interact; barrels only while standing, at the game's kick reach). Ctrl+P opens its item picker. It is a prebuilt
RuffnecKk plugin, installed like Compendium through `companions/manifest.json` `project_files`; pd2rX's settings are
`companions/config/ruffneckk-auto-pickup.toml`.

- Source: RuffnecKk-D2RLoader-Suite `b416411` (`git archive b416411 CMakeLists.txt common third_party
  plugins/auto-pickup`), then these patches in order, each with `git apply` in `src/plugins/auto-pickup`:
  1. [patches/1-pd2rx-340.patch](patches/1-pd2rx-340.patch), `-p4` (BRODIABLO/Diablo#1127).
  2. [patches/2-auto-interact-relays.patch](patches/2-auto-interact-relays.patch), `-p3` (BRODIABLO/Diablo#1202).
  3. [patches/3-interact-while-moving.patch](patches/3-interact-while-moving.patch), `-p3` (BRODIABLO/Diablo#1387).

  Upstream: atsay714/D2R-Pickit 0.10.1, MIT (`LICENSE`, `THIRD_PARTY_NOTICES.md`).
- Build: version `3.0.2+v141.6`, Release, 492,032 bytes. SHA-256
  `f2fcff58f95d5aaca631b63287721c5b900ac4ddaa1d4642b5fdecb059805e0a`.
- pd2rX coexistence: it reads the pd2rX gold cap, observes client commands where core-rules owns the player-action
  entry, and opens Temple chests through core-events' wrapped operation slot.

Replace the DLL only with a rebuild from that source, and update the hash above and in `tools/tests/test_no_game_files.py`
in the same PR.
