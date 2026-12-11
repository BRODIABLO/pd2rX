# Deviation list: Features and data, not yet

Part of the [deviation list](README.md) index.
<!-- split by docs/deviations/_split.py (#2870) -->

## Features and data

### Not yet

| Deviation | Status | Why | Work item |
|---|---|---|---|
| PD2 skill column general | not yet | D2R's skills table has no such column; PD2's D2Common loads it as vanilla 1.13c does (bit 35 of the flags, record byte 8 bit 3), set on the six vanilla general skills, PD2's six attack templates and Force Move. What reads it is not identified ([UR4](https://github.com/synpoox/pd2-resurrected/issues/202) settled only its sibling columns) | [#3170](https://github.com/synpoox/pd2-resurrected/issues/3170) |
| PD2 missile columns LevRange, Qty and SpecialSetup | not yet | D2R's missiles table has no such columns | [#3170](https://github.com/synpoox/pd2-resurrected/issues/3170) |
| PD2 weapon spell columns stat1-3, calc1-3, spelldesc, spelldescstr, spelldesccalc | not yet | D2R's weapons table has no such columns | [#3170](https://github.com/synpoox/pd2-resurrected/issues/3170) |
| Guild, arena and ladder labels keep D2R's text (20 keys, `CapsJoinMenu4` to `Guild Portal`) | not yet | the guild labels come with guilds ([#339](https://github.com/synpoox/pd2-resurrected/issues/339)) and the ladder labels with online play, both in the beta; the arena labels stay D2R's, as PvP is cut | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Season trophies and "of Clout" uniques (`Dclone Trophy`, `Rathma Trophy`, `DcloneClout`, `RathmaClout`) | not yet | they reward a league, so they wait for multiplayer ([#153](https://github.com/synpoox/pd2-resurrected/issues/153)) | [#2127](https://github.com/synpoox/pd2-resurrected/issues/2127), beta |
| Guild halls (Guild 1 to 5) | not yet | the beta's last feature, low priority ([#151](https://github.com/synpoox/pd2-resurrected/issues/151)); PD2's guild level types 46 and 50 come with them | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Online play and ladder | not yet | multiplayer comes in the beta and after it (roadmap) | [#2127](https://github.com/synpoox/pd2-resurrected/issues/2127), beta |
| Guilds | not yet | cut in spec [#41](https://github.com/synpoox/pd2-resurrected/issues/41) with the online layer; the cut is reversed and guilds come with multiplayer ([#339](https://github.com/synpoox/pd2-resurrected/issues/339)) | [#339](https://github.com/synpoox/pd2-resurrected/issues/339), beta |
| Dclone's arena: the player arrives at a moved spot, not PD2's DS1 spawn | not yet | core-events moves the arriving player on level 170 to the `arrival` tile (`plugin/placements/dclone.cpp`, [#1260](https://github.com/synpoox/pd2-resurrected/issues/1260)); the owner wants PD2's DS1 spawn (2026-12-09). Lucion and Rathma already land at the default spawn, as PD2 does | [#3179](https://github.com/synpoox/pd2-resurrected/issues/3179) |
