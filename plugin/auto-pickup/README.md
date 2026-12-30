# Auto Pickup

`d2rl-ruffneckk-auto-pickup.dll` picks up selected items and gold while walking or after a cast, routes potions to
belt columns, and opens chests, searchable corpses, rocks and weapon and armor racks within 4 units, while standing or walking (Auto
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
  6. [patches/6-sdk-pickup.patch](patches/6-sdk-pickup.patch), `-p3` (BRODIABLO/Diablo#1694).

  Upstream: atsay714/D2R-Pickit 0.10.1, MIT (`LICENSE`, `THIRD_PARTY_NOTICES.md`).
- Build: version `3.1.0+v142.3`, Release, 460,800 bytes. SHA-256
  `a308a79fe0975f2959009b9a728edbd76fcce46b529ab8574e4286dfce6ffa6d`. Configure the export's
  `plugins/auto-pickup` folder itself (`cmake -S plugins/auto-pickup -G "Visual Studio 17 2022" -A x64`): the export
  has no `plugins/CMakeLists.txt`, so its root does not configure. The DLL embeds `LICENSE` and the notices, so a
  CRLF export gives another hash.
- Target: D2RLoader 1.4.2, with no D2RCore address or bytes pinned. Item, potion and gold pickup, the carried-gold
  limit, the reach check and object opening go through the loader's services.
- pd2rX coexistence: it observes client commands where core-rules owns the player-action entry. On D2RLoader 1.4.2 it
  takes the carried-gold limit from the loader's `getGoldLimits` and opens objects through its World service, so it
  uses neither the pd2rX gold cap bytes nor core-events' wrapped chest slot. The flat 5,000,000 cap waits on
  BRODIABLO/Diablo#1407, and the Temple chests on BRODIABLO/Diablo#1433.

## Pickup

The plugin chooses an item with its own scan (selection, distance, clear line, belt columns), then asks the loader's
Item service (`pickUpGroundItem`, PluginSDK 0.6.0) to pick it up. While the cursor holds an item it asks for nothing.

- Items: `Automatic`, which fills stacks and tomes. When it returns `Unavailable`, `Place` puts the item in the first
  free inventory cell. With core-rules loaded that happens for every item that needs a new cell
  (BRODIABLO/Diablo#1828), so until then a stack that fits only in part becomes a second stack.
- Potions: `Place` with the exact belt slot of the chosen column, or into the inventory with `inventory_fallback`.
- Gold: `Automatic` with the plugin's own range, never at a full purse.
- An item out of reach or behind an obstacle has no retry delay, and the scan tries the next nearest one. Any other
  refusal waits one second.
- Without the Unit, Inventory, Item or Network service, pickup stays off with one warning in the log and Auto
  Interact still runs.
- `diagnostics_enabled = true` under `[teleport]` logs one `check pickup` line per request: source, kind, code, call,
  belt slot, place and result.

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
