# Auto Pickup

`d2rl-ruffneckk-auto-pickup.dll` picks up selected items and gold while walking or after a cast, routes potions to
belt columns, and opens chests, rocks and weapon and armor racks within the game's own reach (Auto Interact). Ctrl+P
opens its item picker. It is a prebuilt RuffnecKk plugin, installed like Compendium through `companions/manifest.json`
`project_files`; pd2rX's settings are `companions/config/ruffneckk-auto-pickup.toml`.

- Source: RuffnecKk-D2RLoader-Suite `b416411` `plugins/auto-pickup`, plus the BRODIABLO/Diablo patches
  `plugin-dev/auto-pickup/experiments/1127-pd2rx-340/1127-pd2rx-340.patch` and
  `plugin-dev/auto-pickup/experiments/1202-auto-interact-relays/1202-auto-interact-relays.patch` (BRODIABLO/Diablo#1127,
  BRODIABLO/Diablo#1202). Upstream: atsay714/D2R-Pickit 0.10.1, MIT (`LICENSE`, `THIRD_PARTY_NOTICES.md`).
- Build: version `3.0.2+v141.5`, Release, 492,032 bytes. SHA-256
  `71f91219c713ead0a91a090a19979a2b583bb6e918f1d6ecd33a2b705ceac163`.
- pd2rX coexistence: it reads the pd2rX gold cap, observes client commands where core-rules owns the player-action
  entry, and opens Temple chests through core-events' wrapped operation slot.

Replace the DLL only with a rebuild from that source, and update the hash above and in `tools/tests/test_no_game_files.py`
in the same PR.
