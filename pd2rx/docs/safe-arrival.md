# Safe after a loading screen

pd2rX rule, no PD2 source ([BRODIABLO/Diablo#2057](https://github.com/BRODIABLO/Diablo/issues/2057)). Code: `plugin/core-rules/skill/safe_arrival.cpp`,
`plugin/core-rules/skill/safe_arrival_input.h` and `plugin/core-rules/skill/safe_arrival.h`; host check `plugin/tests/safe_arrival_check.cpp`. PluginSDK 0.6.0 listeners only.

- **Starts** when a player joins, when the host moves a player to another area (`LevelEntryEvent`: stairs, doors, portals, waypoints), or when a
  player is in another area more than 100 subtiles away one frame later (an NPC's ride, a map portal, a boss script). Walking over a border
  and Teleport reach less far.
- **Ends** with the player's first command to move, attack, cast, change a skill, or use an item or object, or after 60 seconds of game time. The
  game sends some walks by itself, so at the host's PC a walk counts only while the player presses something; a guest's counts one second after
  the arrival.
- **The first 10 frames:** a command may still be from before the arrival. At the host's PC one counts at once when the player pressed any key,
  mouse or pad button since the arrival. A guest's input is not known: a skill change or an item counts at once, an attack, cast or object as soon as
  it shows in the guest's mode, also after the walk to the target. Not covered: a guest who uses an object that shows no mode (a waypoint) that early.
- **Stops** hits, crushing blows, life ticks and every timed state a monster puts on the player. Rathma's teleport lock (`disable_tele`) stays.
- **Summons** are safe until each hits something. The SDK names no owner for a mercenary or an Iron Golem, so both are safe only with one player in
  the game.
- **Switch:** `[safe_loading] enabled` in `core-rules.toml` (`d2rloader/config`). It is on by default and works at once. The host's counts for everyone.
- **Trace:** `safe-arrival-trace on` (dev, off at start, works at once) logs each protected arrival and each act that ends the protection. Without it only
  the counters in `core-rules` count them.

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
