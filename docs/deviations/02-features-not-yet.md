# Deviation list: Features and data, not yet

Part of the [deviation list](README.md) index.
<!-- split by docs/deviations/_split.py (#2870) -->

## Features and data

### Not yet

| Deviation | Status | Why | Work item |
|---|---|---|---|
| PD2 missile LevRange | not yet | the PD2 server missile constructor (`D2Game.dll` RVA `0x6f930`) sets lifetime from signed `Range + LevRange * lvl` unless the create parameters specify a lifetime. D2R supports the same expression in `Range`. The port uses constant `Range` values on the 15 PD2-only missiles with a nonzero level term | [#3228](https://github.com/synpoox/pd2-resurrected/issues/3228) |
| Guild, arena and ladder labels keep D2R's text (20 keys, `CapsJoinMenu4` to `Guild Portal`) | not yet | the guild labels come with guilds ([#339](https://github.com/synpoox/pd2-resurrected/issues/339)) and the ladder labels with online play, both in the beta; the arena labels stay D2R's, as PvP is cut | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Season trophies and "of Clout" uniques (`Dclone Trophy`, `Rathma Trophy`, `DcloneClout`, `RathmaClout`) | not yet | they reward a league, so they wait for multiplayer ([#153](https://github.com/synpoox/pd2-resurrected/issues/153)) | [#2127](https://github.com/synpoox/pd2-resurrected/issues/2127), beta |
| Guild halls (Guild 1 to 5) | not yet | the beta's last feature, low priority ([#151](https://github.com/synpoox/pd2-resurrected/issues/151)); PD2's guild level types 46 and 50 come with them | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Online play and ladder | not yet | multiplayer comes in the beta and after it (roadmap) | [#2127](https://github.com/synpoox/pd2-resurrected/issues/2127), beta |
| Guilds | not yet | cut in spec [#41](https://github.com/synpoox/pd2-resurrected/issues/41) with the online layer; the cut is reversed and guilds come with multiplayer ([#339](https://github.com/synpoox/pd2-resurrected/issues/339)) | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Dclone's arena: the player arrives at a moved spot, not PD2's DS1 spawn | not yet | core-events moves the arriving player on level 170 to the `arrival` tile (`plugin/placements/dclone.cpp`, [#1260](https://github.com/synpoox/pd2-resurrected/issues/1260)); the owner wants PD2's DS1 spawn (2026-12-09). Lucion and Rathma already land at the default spawn, as PD2 does | [#3179](https://github.com/synpoox/pd2-resurrected/issues/3179) |

The Season 14 `skills.txt` missile references and `missiles.txt` child references identify these owners for the nonzero `LevRange` cells.

- Sorceress Blaze and Uber Talic Blaze use `blaze2dotfiremedium` and `blaze2dotfiresmall` (1 per level).
- `Meteor` and `A3 Merc Meteor` use `firesmallmeteor` and `firemediummeteor` (25 per level) through `meteorcenter` and `A3 Merc meteorcenter`. The same children appear on `meteorcenter2`, which has no direct skill-table reference.
- `MegademonBlazeBoss` uses `megademonblazeMapBoss` (25 per level). `KanemithBossBlaze` and `KanemithFirestorm` use `kanemithblaze2dotfiremedium` and `kanemithblaze2dotfiresmall` (1 per level). The Firestorm parent `kanemithfirestormmaker` sets the term to zero.
- `RathmaDeath` uses `rathmafiremedium` and `rathmafiresmall` through `rathmacenter` and `rathmafireexplode` (1 per level). `RathmaBoneSpear` and `RathmaTeethNova` add `rathmafiredot` (1 per level). `NihlathakMapMobSpawn` uses `rathmafiremedium_short` (1 per level).
- `UberMadawcCursedAxe` uses `ubermadawccurseapply` and `UberMadawcOWAxe` uses `ubermadawcowapply` (25 per level). `BruteMoltenBoulder` uses `brutemoltenboulder` (-1 per level). `IskatuBlizzard` uses `iskatublizcenter` (15 per level).
