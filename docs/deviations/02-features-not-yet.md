# Deviation list: Features and data, not yet

Part of the [deviation list](README.md) index.
<!-- split by docs/deviations/_split.py (#2870) -->

## Features and data

### Not yet

| Deviation | Status | Why | Work item |
|---|---|---|---|
| PD2 skill column general | not yet | D2R's skills table has no such column; PD2's D2Common loads it as vanilla 1.13c does (bit 35 of the flags, record byte 8 bit 3), set on the six vanilla general skills, PD2's six attack templates and Force Move. What reads it is not identified ([UR4](https://github.com/synpoox/pd2-resurrected/issues/202) settled only its sibling columns) | [#3170](https://github.com/synpoox/pd2-resurrected/issues/3170) |
| PD2 missile columns LevRange, Qty and SpecialSetup | not yet | D2R's missiles table has no such columns | [#3171](https://github.com/synpoox/pd2-resurrected/issues/3171) |
| PD2 weapon spell columns stat1-3, calc1-3, spelldesc, spelldescstr, spelldesccalc | not yet | D2R's weapons table has no such columns | [#3172](https://github.com/synpoox/pd2-resurrected/issues/3172) |
| Guild, arena and ladder labels keep D2R's text (20 keys, `CapsJoinMenu4` to `Guild Portal`) | not yet | the guild labels come with guilds ([#339](https://github.com/synpoox/pd2-resurrected/issues/339)) and the ladder labels with online play, both in the beta; the arena labels stay D2R's, as PvP is cut | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Season trophies and "of Clout" uniques (`Dclone Trophy`, `Rathma Trophy`, `DcloneClout`, `RathmaClout`) | not yet | they reward a league, so they wait for multiplayer ([#153](https://github.com/synpoox/pd2-resurrected/issues/153)) | [#2127](https://github.com/synpoox/pd2-resurrected/issues/2127), beta |
| Guild halls (Guild 1 to 5) | not yet | the beta's last feature, low priority ([#151](https://github.com/synpoox/pd2-resurrected/issues/151)); PD2's guild level types 46 and 50 come with them | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Online play and ladder | not yet | multiplayer comes in the beta and after it (roadmap) | [#2127](https://github.com/synpoox/pd2-resurrected/issues/2127), beta |
| Guilds | not yet | cut in spec [#41](https://github.com/synpoox/pd2-resurrected/issues/41) with the online layer; the cut is reversed and guilds come with multiplayer ([#339](https://github.com/synpoox/pd2-resurrected/issues/339)) | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Controller: multi-buy a full stack in a shop | not yet | PD2's LT + X clashes with Controller QoL; the chosen chord LB + Y is not built ([controller](../controller.md)). Whether D2R's hold-to-bulk-buy is enough is not decided | [#3180](https://github.com/synpoox/pd2-resurrected/issues/3180) |
| The key drop rule's odds doubling on a monster with stat 493 (`map_glob_skirmish_mode`) is left out | not yet | PD2 rolls every key-drop TC twice as often on such monsters (`mult` 2); the port sets the stat on fortified native-map monsters (port id 546, `maps/native_area.h`), but `key_drops.cpp` never doubles | [#3176](https://github.com/synpoox/pd2-resurrected/issues/3176) |
| Dclone's arena: the player arrives at a moved spot, not PD2's DS1 spawn | not yet | core-events moves the arriving player on level 170 to the `arrival` tile (`plugin/placements/dclone.cpp`, [#1260](https://github.com/synpoox/pd2-resurrected/issues/1260)); the owner wants PD2's DS1 spawn (2026-12-09). Lucion and Rathma already land at the default spawn, as PD2 does | [#3179](https://github.com/synpoox/pd2-resurrected/issues/3179) |
| Map bosses drop no dcbl (Pure Demonic Essence) | not yet | PD2 has no dcbl treasure class: ProjectDiablo.dll drops it, with map stat 211 `map_glob_boss_dropubermats` (the Outer Void Map unique) among its sources. The port drops dcbl only from the Outer Void's steps and does not read stat 211. PD2 parity, not the old 1-in-9 wrapper (owner, 2026-12-09) | [#3178](https://github.com/synpoox/pd2-resurrected/issues/3178) |
| levels `Teleport` 3 (Realm of Terror, Sanctuary Of Sin Map, Imperial Boss Map, Monastery Map) reads as 1 | not yet | PD2's 3 refuses a teleport past the level's `blocker_teleport_*` objects. The objects are back ([#2372](https://github.com/synpoox/pd2-resurrected/issues/2372)) and levels 189, 194 and 212 open natively with `Teleport` 1, but the blocker check was removed ([#1230](https://github.com/synpoox/pd2-resurrected/issues/1230)). The Monastery Map (231) stays cut | [#3177](https://github.com/synpoox/pd2-resurrected/issues/3177) |
