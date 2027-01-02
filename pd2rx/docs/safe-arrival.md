# Safe after a loading screen

pd2rX rule, no PD2 source ([BRODIABLO/Diablo#2057](https://github.com/BRODIABLO/Diablo/issues/2057)). Code: `plugin/core-rules/skill/safe_arrival.cpp`,
`plugin/core-rules/skill/safe_arrival_input.h` and `plugin/core-rules/skill/safe_arrival.h`; host check `plugin/tests/safe_arrival_check.cpp`. PluginSDK 0.6.0 listeners only;
a summon's player is read from the game.

- **Starts** when a player joins, when the host moves a player to another area (`LevelEntryEvent`: stairs, doors, portals, waypoints), or when a
  player is in another area more than 100 subtiles away one frame later (an NPC's ride, a map portal, a boss script). Walking over a border
  and Teleport reach less far.
- **Ends** with the player's first command to move, attack, cast, change a skill, or use an item or object, or after 60 seconds of game time. The
  game sends some walks by itself, so at the host's PC a walk counts only with a press, like a pickup (next point). This includes the walk to an
  item or a chest after a click on its name or a pad button. A guest's walk counts one second after the arrival.
- **Pickups and objects:** D2RLoader picks up gold near the player by itself (`[d2rcore.gold]`, also while standing) with the same command as a click
  (`16h`). At the host's PC a walk, a pickup or an object (`41h`) counts only within 0.4 seconds of a key, mouse or pad button, or while a key, a mouse
  button or the left stick is held; a held pad button or a held click on an item's name counts for the 0.4 seconds only. Tab, Enter, Shift, Ctrl,
  Alt, Caps, Esc, Print and Windows do not count. A guest's press is not known, so their pickup counts only when the item can still be
  read after it and is not gold. Not covered: a guest who clicks gold within reach, or an item within reach that goes into a stack, stays safe until
  the next act. A pickup farther away starts with a walk, which counts.
- **The first 10 frames:** a command may still be from before the arrival. At the host's PC one counts at once when the player pressed any key,
  mouse or pad button since the arrival. A guest's input is not known: a skill change or a used item counts at once, an attack, cast or object as soon as
  it shows in the guest's mode, also after the walk to the target. Not covered: a guest who uses an object that shows no mode (a waypoint) that early.
- **Stops** hits, crushing blows, life ticks and every timed state a monster puts on the player. Rathma's teleport lock (`disable_tele`) stays.
- **Summons** are safe with their own player, until each hits something. Thorns only return damage, so they do not count
  (`ThornsDealt`, set in `plugin/core-rules/skill/thorns.cpp`): on a missile hit they are dealt before the loader judges that hit. `UnitInfo::owner` is empty for a summon
  ([D2RLoader/D2RLoader#272](https://github.com/D2RLoader/D2RLoader/issues/272)), so its player comes from its AI data (`plugin/common/kill_owner.h`). A
  mercenary is safe only with one player in the game.
- **Switch:** `[safe_loading] enabled` in `core-rules.toml` (`d2rloader/config`). It is on by default and works at once. The host's counts for everyone.
- **Trace:** `safe-arrival-trace on` (dev, off at start, works at once) logs each protected arrival and each act that ends the protection. Without it only
  the counters in `core-rules` count them.

## Commands sent without a press

| Command | Sent by | Here |
|---|---|---|
| Walk (`01h` to `04h`, `42h`) | the game, for example after a door | needs a press; a guest's counts after one second |
| Pickup (`16h`), gold only | D2RLoader on the picking player's PC, host and guest | needs a press; a guest's gold never counts |
| Skill at a point (`05h`, `0Ch`) | `whirlwind_follow.cpp`, while the player spins | the cast ended the protection before |
| Stash gold (`27h`), shared stash (`55h`, `63h`), cosmetics (`65h`) | core-ui, core-rules, D2RLoader | no acts, never end it |

These send no client command: Auto Interact (chests and other objects) and Auto Pickup (its item pickup is off in pd2rX) call the SDK's `operateObject` and
`pickUpGroundItem` on the host, and a guest's Auto Interact asks the host over its own channel. Auto Waypoint activates on the host's game thread. So
nothing known sends `41h` by itself, and a guest's object command counts. No case is known of the game sending a skill change (`3Ch`) by itself.

## Core-rules' own damage

| Path | How it respects the protection |
|---|---|
| Hits dealt by core-rules (static field, splash, thorns, spears, missiles, vengeance) | they call the game's deal function, which the loader replaces: `HitEvent`, cancelled |
| Crushing blow (`item/crushing_blow.cpp`) | `CrushingBlowEvent`. Its listener writes PD2's amount at priority 0, so this rule's runs later, at `INT32_MIN + 1`, and writes 0 |
| Open wounds (`item/crushing_blow.cpp`) | put with `NewStateList`, so the event says `Native`, not `ItemOpenWounds`: rejected because a monster is the source. A list from before the arrival: `LifeTickEvent`, amount 0 |
| Curses, state on hit, debuffs (`item/curses.cpp`, `missile/hit_effects.cpp`, `skill/common.h`) | `NewStateList`: `Native`, rejected |
| Uber Madawc's axes (`missile/target_debuff.cpp`) | `applyTimedState`: `Plugin`, rejected |
| Map modifiers (core-events `maps/`) | they change monsters' stats and put one state on the player with no source, which stays. The damage is the monsters' hits |
| Boss scripts (core-events) | life is written on bosses only; what they cast arrives as hits and states |

Leech, mana drain and a monster's item effects on a hit run before the loader's hit decision, so a cancelled hit still has them.

## Notice

The rules come from `safe_loading.cpp` and `player_input.cpp` of the Skorbis QoL Bundle
([Skorbis/d2rl-skorbis-suite](https://github.com/Skorbis/d2rl-skorbis-suite), commit `22b647f37f9b68de3f3bc6e4adfa9fd831064fde`), MIT License,
Copyright (c) 2026 Skorbis. `NOTICE.md` has the license text under "Skorbis Ingame Wiki".
