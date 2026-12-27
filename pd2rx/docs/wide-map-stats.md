# Wide map penalties (BRODIABLO/Diablo#1800)

A map saves each stat as `value + Save Add` in `Save Bits` bits. A value below the stat's minimum is not cut to the
minimum: the game stores it as the range's **maximum**, already when the map is made. So a -21% attack speed penalty read
+107%, and a -61% defense penalty read about +16,300%.

New maps roll the three penalties that reach past their minimum on rows with more range:

| New stat (ID) | Replaces | Range of the new row | Range of the old row | Rolls on a new map |
|---|---|---|---|---|
| `map_play_ias_wide` (673) | `map_play_fasterattackrate` (504) | -200 to 311 | -20 to 107 | -45 to +60 |
| `map_play_fcr_wide` (674) | `map_play_fastercastrate` (505) | -200 to 311 | -20 to 107 | -45 to +60 |
| `map_play_ac%_wide` (675) | `map_play_ac%` (463) | -500 to 523 | -60 to 16323 | -75 to -40 |

- -45: the Tier 3 and 4 corruption's -35 plus the Corrupted Warlock's Ear's -10. +60: the Outer Void Map (unique maps take
  no speed corruption). -75: the "of Disintegration" suffix.
- The five `map-play-*` properties write the new stats. The old rows keep their id, `Save Bits` and `Save Add`, so maps
  saved before stay as they are, a maximum stored in place of a penalty included.
- A map made before can still take an Ear, and then holds an old stat and its new twin. The map effect adds the two
  (`native_stats::OneRoll`); the tooltip shows one line for each.
- A group line needs every stat of its group on the item, so the new speed rows have their own group (`dgrp` 9).
- Send bits are signed and hold every roll: 10 for the speeds, 16 for defense (as the old row).
- The IDs are above 511, the retail item format's limit. D2RLoader's extended item format has a 16-bit stat ID
  (`pd2rx/docs/beacon-identity.md`), and pd2rX's saved maps already hold stats such as 551 (`map_glob_extra_boss`).
