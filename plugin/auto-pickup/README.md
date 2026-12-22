# Auto Pickup

`d2rl-ruffneckk-auto-pickup.dll` picks up selected items and gold while walking or after a cast, routes potions to
belt columns, and opens chests, rocks and weapon and armor racks within 4 units, while standing or walking (Auto
Interact; barrels only while standing, at the game's kick reach). Ctrl+P opens its item picker. It is a prebuilt
RuffnecKk plugin, installed like Compendium through `companions/manifest.json` `project_files`; pd2rX's settings are
`companions/config/ruffneckk-auto-pickup.toml`.

- Source: RuffnecKk-D2RLoader-Suite `b416411`, exported with LF line endings (`git -c core.autocrlf=false
  -c core.eol=lf archive b416411 CMakeLists.txt common third_party plugins/auto-pickup`), then these patches in
  order, each with `git -c core.autocrlf=false apply` in the export's `plugins/auto-pickup`, outside any Git
  repository (inside one, `git apply` skips the files and still exits 0):
  1. [patches/1-pd2rx-340.patch](patches/1-pd2rx-340.patch), `-p4` (BRODIABLO/Diablo#1127).
  2. [patches/2-auto-interact-relays.patch](patches/2-auto-interact-relays.patch), `-p3` (BRODIABLO/Diablo#1202).
  3. [patches/3-interact-while-moving.patch](patches/3-interact-while-moving.patch), `-p3` (BRODIABLO/Diablo#1387).
  4. [patches/4-loader-142-services.patch](patches/4-loader-142-services.patch), `-p3` (BRODIABLO/Diablo#1402).

  Upstream: atsay714/D2R-Pickit 0.10.1, MIT (`LICENSE`, `THIRD_PARTY_NOTICES.md`).
- Build: version `3.0.2+v142.1`, Release, 451,584 bytes. SHA-256
  `30b8647cb22d5c74ece3d001334637023e53f0f7a029ee5c3eaf1a35d8c8b57f`. The DLL embeds `LICENSE` and the notices, so
  a CRLF export gives another hash.
- Target: D2RLoader 1.4.2, with no D2RCore address or bytes pinned. The carried-gold limit, the reach check and
  object opening go through the loader's services.
- pd2rX coexistence: it observes client commands where core-rules owns the player-action entry. On D2RLoader 1.4.2 it
  takes the carried-gold limit from the loader's `getGoldLimits` and opens objects through its World service, so it
  uses neither the pd2rX gold cap bytes nor core-events' wrapped chest slot. The flat 5,000,000 cap waits on
  BRODIABLO/Diablo#1407, and the Temple chests on BRODIABLO/Diablo#1433.

Replace the DLL only with a rebuild from that source, and update the hash above and in `tools/tests/test_no_game_files.py`
in the same PR.
