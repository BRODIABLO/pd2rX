# Auto Pickup

`d2rl-ruffneckk-auto-pickup.dll` picks up selected items and gold while walking or after a cast, routes potions to
belt columns, and opens chests, rocks and weapon and armor racks within 4 units, while standing or walking (Auto
Interact; barrels only while standing, at the game's kick reach). A TCP/IP guest gets Auto Interact too: it picks
the object with its own settings and its host opens it (BRODIABLO/Diablo#1337). Ctrl+P opens its item picker. It is a prebuilt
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
  5. [patches/5-tcpip-guest-interact.patch](patches/5-tcpip-guest-interact.patch), `-p3` (BRODIABLO/Diablo#1337).

  Upstream: atsay714/D2R-Pickit 0.10.1, MIT (`LICENSE`, `THIRD_PARTY_NOTICES.md`).
- Build: version `3.0.2+v142.2`, Release, 461,824 bytes. SHA-256
  `e4fbaff53cb2020d2b3537626923ee35a0db47b90e14bf8d9358d41d974792cb`. The DLL embeds `LICENSE` and the notices, so
  a CRLF export gives another hash.
- Target: D2RLoader 1.4.2, with no D2RCore address or bytes pinned. The carried-gold limit, the reach check and
  object opening go through the loader's services.
- pd2rX coexistence: it observes client commands where core-rules owns the player-action entry. On D2RLoader 1.4.2 it
  takes the carried-gold limit from the loader's `getGoldLimits` and opens objects through its World service, so it
  uses neither the pd2rX gold cap bytes nor core-events' wrapped chest slot. The flat 5,000,000 cap waits on
  BRODIABLO/Diablo#1407, and the Temple chests on BRODIABLO/Diablo#1433.

## TCP/IP guests

A guest has no game thread, so it scans its own copy of the game on the UI thread and sends the host "open object X"
over a private SDK channel, with its range and locked-chest choice. The host names the sender with `getPeerPlayer`,
never from the message, and checks on its game thread that the object is in that player's level, within that range
(at most 20), of a loot kind, unused, unblocked, and locked only for an opted-in guest with a key. It then runs
`operateObject` for that player; where the game's close-range gate applies (range 0, barrels) it asks
`canOperateObject` first, as for its own player. Requests are rate-limited on both sides. A refusal is logged once per
cause on both sides, and a guest also logs once why it asks for nothing (out of range, type off, locked). The host
serves guests only while its own Auto Interact is on. Item and gold pickup is unchanged: the host's walking and
post-cast settings decide what it picks up for a guest.

Replace the DLL only with a rebuild from that source, and update the hash above and in `tools/tests/test_no_game_files.py`
in the same PR.
