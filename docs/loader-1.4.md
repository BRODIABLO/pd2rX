# Updating to D2RLoader 1.4

PD2 Resurrected supports **D2RLoader 1.4.0-beta only** ([#3119](https://github.com/Project-Resurrected/pd2-resurrected/issues/3119)).
**1.4.1-beta and other later builds, and 1.3.1 and older, are not supported** until a release says so. The launcher
refuses Play on any other loader build. The mod's own plugins still load on any 1.4.x, so a manual install on another
build is not blocked, but it is unsupported.

Releases 0.4.0-alpha to 0.5.0-alpha were published as accepting any 1.4.x, and the launcher keeps that for them. Stay on
1.4.0-beta with them too.

## Before you update the mod

1. **Back up your characters**: `Saved Games\Diablo II Resurrected\mods\PD2Resurrected\`.
2. **Spend personal-stash gold above 2,500,000.** The first load on 1.4 drops anything over that cap, and it does not
   come back.
3. **Update D2RLoader to 1.4.0-beta yourself first**, from https://d2rloader.net/. Neither the launcher nor the mod installs or updates
   the loader. Then update PD2 Resurrected (launcher: `Update`; manual: see below).
4. Use launcher 0.2.1 or later. Older launchers keep the previous PD2R release and offer no update until they update
   themselves.

## Saves are one-way

The first time D2RLoader 1.4 saves a character, it rewrites the save, and the shared stash, in its new format.
**D2RLoader 1.3.1 cannot read them afterwards**: a converted shared stash stops every character in the folder from
entering a game on 1.3.1. Keep your backup if you might go back.

## Bundled plugins that changed

- **No longer bundled:** Mercenary Drop On Hire (replaced by the loader's `drop_mercenary_equipment_on_hire`) and Item
  Roll Ranges (the loader's `item_stat_ranges` replaces only part of it; see [deviations](deviations.md)). The mod's loader
  config turns both options on, unless you already set them yourself. Neither is yet game-checked on 1.4.
- **Dropped:** Controller QOL Updates. pd2rX no longer ships it, so its controller features are gone. Delete `Controller QOL Updates.dll`
  from `d2rloader\plugins\` if an earlier release left it there.
- **Dropped:** Progressive Affixes. core-rules sets PD2's magic and rare affix counts itself. Delete a copy left in the mod's
  plugins folder (the installer does): it would start and change crafted affix counts. A copy in the game-wide
  `d2rloader\plugins\` loads before core-rules and still works: it keeps its own crafted weights and any lower magic limits from
  its config. The launcher and a manual unpack do not touch that folder, so delete `d2rl-ruffneckk-progressive-affixes.dll` from it
  yourself.
- **Built into core-rules:** Bind and Summon. pd2rX no longer ships `bind-and-summon.dll`.
- **New builds for 1.4:** Left Click Auras and Pyre Stash Search. The loot filter is pd2rX's own, Ruff Loot Filter.

The launcher removes files an earlier release installed, as long as you have not changed them; it never touches a file
no release shipped, such as a config a plugin wrote itself. D2RLoader 1.4.2 can rewrite
`ruffneckk-progressive-affixes.toml`; the launcher then keeps it as a changed file. It does nothing without its DLL and
can be deleted. With a manual install, delete these from `mods\PD2Resurrected\d2rloader\plugins\` before unpacking, if
they are there: `Controller QOL Updates.dll`, `Item Roll Ranges.dll`, `d2rl-mercenary-drop-on-hire.dll`,
`BindAndSummon.dll`, `bind-and-summon.dll`, `d2rl-celestialrayone-left-click-auras.dll` and `d2rl-ruffneckk-progressive-affixes.dll`. These old
files in `d2rloader\config\` are no longer read and can be deleted: `controller-qol-updates.toml`,
`item-roll-ranges.toml`, `celestialrayone.left-click-auras.toml` and `ruffneckk-progressive-affixes.toml`. Keep
`bindandsummon.toml` and `bind-and-summon.toml`: core-rules reads the first one it finds, in that order. The
repository's `tools\install.ps1` removes the dropped DLLs and those configs when it installs the companions: it deletes
the ones an earlier run of it installed and moves the rest into its backup folder (not with `-KeepExtras`).

## Bundled companions on 1.4

Pins are in [`companions/manifest.json`](../companions/manifest.json). Every load result below is on **D2RLoader
1.4.0-beta** with D2R 3.4.0; no other 1.4.x build is tested. "Loads" is not a feature check: anything not listed as
checked is **not yet game-checked on 1.4**.

| Companion | Source and version | Load result on 1.4.0-beta | Known restrictions on 1.4 |
|---|---|---|---|
| Ruff Loot Filter | built from `plugin/ruff-loot-filter` as `loot-filter.dll` | Uses `loot-filter.toml` and `/filter` | Runs on D2RLoader 1.4.2. On another game image it loads, logs one line and stays off. Packed verification required before distribution |
| Pyre Stash Search | Pyre-Flies/D2R-Mods `release-2026.12.02.1`, 1.4.0+rev.0 | loads, no errors ([#2725][p2725]) | searching not yet game-checked on 1.4 |
| Buff HUD | Pyre-Flies/d2rl-buff-hud `v1.3.1+rev.3` (a 1.3.1-era build) | loads ([runtime audit][r]) | the Blood Golem aura opt-out needs a 3.3 game; the HUD itself is not yet game-checked on 1.4 |
| Left Click Auras | [pd2rX build](../pd2rx/companions/left-click-auras/README.md) of Project-Resurrected/d2r-tools 0.1.1, 0.1.2-pd2rx.1 | needs D2RLoader 1.4.2: Synpoo's 0.1.1 turns every part off there (BRODIABLO/Diablo#1437) | TCP/IP with several players is unchecked |
| Cast Triggers | Project-Resurrected/d2r-tools, 1.2.0 (`companions/manifest.json`) | activated on loader 1.4 ([#2540][i2540]); the retired Hub build 1.1.12 loaded inert ([runtime audit][r]) | live skill-on-cast (Ormus' Robes, cast-skill items) and skill-on-block procs not yet game-checked on 1.4 |
| Ethereal Item Rules | RuffDood/RuffnecKk-D2RLoader-Suite `v1.4.2`, 1.0.3 | loads, no problem line ([runtime audit][r]) | item results not yet game-checked on 1.4 |
| [Death Recap](#death-recap) | [d2r-tools e56e0eeb](https://github.com/Project-Resurrected/d2r-tools/tree/e56e0eeb22c1ee953c36fa1439aaa0f6208781ac/plugins/death-recap), [pd2rX build](https://github.com/BRODIABLO/Diablo/tree/main/plugin-dev/death-recap) `0.1.0-alpha.2.pd2rx.1` | mod-scoped, after gameplay plugins (#3449) | partial observations, see below |
| DPS Counter | Project-Resurrected/d2r-tools `release-2026.12.14.1`, 1.1.0 | 1.0.1 loaded, counter on ([runtime audit][r]) | the audit did not run the pinned 1.1.0; the display is not yet game-checked on 1.4 |
| Potion Counter | Project-Resurrected/d2r-tools `release-2026.11.18.2`, 1.0.1 | loads, counter on ([runtime audit][r]) | the display is not yet game-checked on 1.4; no counts under the controller HUD ([#1469][i1469]) |

[r]: research/loader-1.4.0/lanes/r-runtime.md
[p2725]: https://github.com/Project-Resurrected/pd2-resurrected/pull/2725
[p2738]: https://github.com/Project-Resurrected/pd2-resurrected/pull/2738
[i1469]: https://github.com/Project-Resurrected/pd2-resurrected/issues/1469
[i2540]: https://github.com/Project-Resurrected/pd2-resurrected/issues/2540
[i2701]: https://github.com/Project-Resurrected/pd2-resurrected/issues/2701

## Death Recap

While dead, click the chart beside Continue or press RB. Hover an attacker or damage type for details.
On controller, use D-pad up/down for attackers and left/right for damage types. Click the chart again
or press LB to hide it. Continue remains available with Escape or Start. The summary never opens automatically.

The summary closes on revival. There is no shortcut to open it while alive. Old bindings are preserved but inactive.

The headline counts recorded HP lost, including verified periodic damage. Healing does not subtract from that
total. Hits Taken counts hits that removed HP. Periodic ticks do not add hits. Damage Taken shows damage types
before overkill. When several types land together, the game caps their combined damage. The summary shows
overkill separately and never guesses how much of each type removed the last HP.

The game keeps a player at 1 HP in a damage tick, so poison, burning and open wounds never strike the last blow.
The summary lists the HP they took, with their attacker, beside the hit that killed.

A partial window or recording gap can leave the totals incomplete. Unassigned HP is already included in the
recorded loss. A separate net change shows what happened to HP where damage and healing could not be
separated. Joined TCP/IP guests see net HP changes only. Replicated updates cannot establish individual
hits, damage types or attackers.

The installer names the mod copy `zz-death-recap.dll` so gameplay plugins claim shared hooks first in
filename order. Keep that order if customizing the loader. Before installing, move any game-wide
`death-recap.dll` or `zz-death-recap.dll` outside the plugins folder. A full source install backs up the mod's
old `death-recap.dll` and keeps `config/death-recap.toml` and your bindings. If using `-KeepExtras` or installing
manually, move the old mod DLL out yourself. Keep only `zz-death-recap.dll` in the mod's plugins folder.

On D2RLoader 1.4.2 pd2rX's build reads hits and burns from the loader's combat listeners, because the loader
replaced the game code the upstream build hooks. `death-recap.log` says at start which source is on, and why one
is off. `death-recap trace on` writes each death's summary to that log.

## Multiplayer

Everyone in a TCP/IP game needs the **same PD2 Resurrected version and the same D2RLoader version**: when the
loader updates, update everyone before playing together.
