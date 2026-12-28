# Map cube recipes (#1306, part of #1303)

Table edits only: `cubemain.txt` (65 rows appended under the existing Catalyst rows), `misc.txt` (`upmp`, `fort`), and the orb strings. Art for the two orbs was already in place (#1292).

Shared choices:
- Maps are Cartographer items (`t1m`, `t2m`, `t3m`). A recipe that changes a map's quality (orbs) uses `usetype,<quality>`, which makes a new random map of the same type and tier. Heroic, corrupt, fortify and the class ear rows use `useitem` with mods, which keeps the map and adds the mods, so the affixes and the stats of earlier recipes stay and stack (d2r-tools `docs/cartographer/tables.md`, "Map level on the item").
- Magic maps: PD2's magic rows (upgrade magic to rare, imbue magic, scour magic, reroll magic, `irma`, three magic maps to one) are in `cubemain.txt` on the `t1me`-`t3me` codes, and since [BRODIABLO/Diablo#1708](https://github.com/BRODIABLO/Diablo/issues/1708) a map they make stays magic. PD2R has no magic maps, so its orb rows take normal maps instead (#3730); pd2rX keeps PD2's rows.
- PD2's stat ids are +53 here: `corruptor` 361 is 414, heroic 458 is 511.
- Refusal rows (op 30) stand directly before the first real row of their group and stop a normal map from taking a heroic or corrupt ingredient, as the Catalyst row does. core-events runs them (`cube_ops.cpp`): the first enabled op-30 row whose inputs all match ends the transmute with nothing made. Fortify is the exception: PD2's three fortify refusal rows are left out, so a normal map takes an Orb of Fortification (#1400).
- Normal maps with equal stats stack to 50 (#1328); magic and rare maps never stack. A recipe takes several maps of one kind with one line and `qty=N` (for example `t2me,nor,qty=3`), and `numinputs` is the summed qty, as in the rune and gem recipes. core-rules counts a stack as its quantity, so one stack of 3 or more, or separate maps, match; the unused leftover is remade by `cube_stacks` and keeps its Area Level. Separate `qty=1` lines of the same type do not match.

## Which maps a row takes ([BRODIABLO/Diablo#1713](https://github.com/BRODIABLO/Diablo/issues/1713))
`cmap` matches Tier 1 to 3 maps only (`m01`-`m29`). `map` matches every tier, through the map's `type2` (`t1me`-`t5me`): `m01`-`m40`. As in PD2:

| Rows | Item type | Tier 1-3 | Tier 4 (`m30`-`m32`) | Tier 5 (`m33`-`m40`, unique) |
|---|---|---|---|---|
| Heroic | `map` | magic, rare | magic, rare | yes |
| Corruption | `map`, then the tier's outcome rows | magic, rare | magic, rare | no (refusal row) |
| Class ears | `map` | magic, rare | magic, rare | no (refusal row) |
| Gem and skull blocks | `map` | yes | yes | yes |
| Orbs, tier upgrade, forced event | `t1me`-`t3me` | yes | no | no |
| Fortify | `t1me`-`t3me`, `t5me` | yes | no | yes |

The plugins read `map` too (itemtypes row 111): normal maps of any stacking tier merge only with equal stats, a stack opened in town gives up one map, whose quality and forced event the event roll reads, and a Worldstone Shard refuses a stack.

A unique map and the Worldstone Shard is the one place this differs from PD2. PD2's roll row (205) takes it, but no outcome row does: the shard comes back, nothing shows, and the map is never marked corrupted (only the hidden `corruptor` roll is left). Before #1713, `cmap` refused it here. pd2rX still refuses it, with its own op-30 row ahead of the roll; a right click says the shard cannot corrupt this item.

## Orbs (PD2 rows 3-20, 1965-1976, 2161-2163)
Per tier, each plain orb row is followed by its imbued row (`urma`, `rrra`, `irra`, `irma`, PD2 1965-1976), which needs the orb alone:
- Angelic (`upma` + rune + perfect gem) and imbued `urma`: magic to rare.
- Horadrim (`rera` + rune + perfect gem) and imbued `rrra`: reroll a rare.
- Zakarum (`imra` + jewel + rune) and imbued `irra`: normal to rare.
- Arcane (`imma` + jewel) and imbued `irma`: normal to magic. `imma` or `irma` alone rerolls a magic map.
- Orb of Destruction (`scou`): magic or rare back to normal.
Changed: every orb row refuses a corrupted map (op 18, `corruptor` 414 equal to 0), as in PD2.

## Tier upgrade (PD2 rows 21-34)
Three same-tier maps of any quality plus `upmp` give one next-tier normal map, for T1 to T2 and T2 to T3: the input lines name no quality, as PD2's rows 21-34. The table has PD2's seven input shapes per tier for its stack layouts (#1324).

## 3 to 1 (PD2 rows 2125-2139)
Three normal maps of a tier (one stack of 3 or more works) give one normal map; three magic (separate items) give one magic, three rare give one rare, and three dungeons one dungeon. Changed: PD2's T1 normal row has an input with no `nor` quality (a bug); the rows here name `nor` for all three tiers, and the magic, rare and dungeon rows are one `qty=3` line (#3730). PD2's disabled duplicate rows are not ported.

## Heroic (PD2 rows 202, 204)
Magic or rare map plus `std`: gated on `heroic` 511 equal to 0 (op 18), so a second `std` is refused; adds the `heroed` flag, +20% magic find, +20% gold, +20% density, +10% experience (PD2's values). Refusal row for normal maps first.

## Corrupt (PD2 rows 203, 205, 211-221)
A roll row (magic or rare map of Tier 1 to 4 + `wss`, `corruptor` 0) adds a random `corruptnum` 1-3000 and returns the shard; the tier's first op-16 outcome row at or above the roll then applies and sets `corruptnum` 3001, PD2's mark, and takes the shard. Tier 1 to 3 have eleven bonus outcomes (thresholds 270 to 2970 in steps of 270) and eight that make a unique map, `m33`-`m40` (2974 to 3000); Tier 4 has ten bonus outcomes (300 to 3000 in steps of 300). The bonus outcomes set the `corrupt` mark (PD2's 78-88, with PD2's per-tier ranges): deadlystrike (`mon-deadly`, density, experience), nofreeze-hp (`mon-nofreeze-hp`: cannot be frozen and monster life, density, experience), swing-cast, damageresist, speed-all, mag-gold, density, arealevel, monster rarity (`map-uniques`), res-all-max and, for Tier 1 to 3, dropjewelry (`map-drop-jewelry`: Jeweler's drop, [#1318](https://github.com/synpoox/pd2-resurrected/issues/1318)). Monster rarity (`map-uniques`) is also on swing-cast, damageresist, speed-all, mag-gold and res-all-max (PD2's 10-15, 15-20, 20-25 per tier). Changes: swing-cast and speed-all use shared-roll combo properties (`map-swing-cast`: `swing1` + `cast1`; `map-speed-all`: `swing1` + `cast1` + `move2`), because a cube output holds 5 mods (`corrupt`, `corruptnum` and three more) and the combo frees the slot for monster rarity.

## Fortify (PD2 rows 1917-1922)
Any map plus `fort` (#1400: a normal map too, and a stack of normal maps gives one fortified map and returns the rest, as the orb rows do; fortified maps do not stack, #3902; PD2 refuses a normal map): +100% monster life, +40% monster damage (magic +20%), -50% density, +100% experience and +100% chance to drop additional items ([#1317](https://github.com/synpoox/pd2-resurrected/issues/1317)) from monsters that are no map boss (a map boss gives its normal experience and has a 25% chance of the extra drop), +30% faster run/walk for the player (PD2: player velocity 30). The rows add only `map-glob-skirmish-mode` and `map-play-velocitypercent`, as PD2's do. core-events gives the rest, from the skirmish stat on the monster: the experience is a second kill award ([#3623](https://github.com/Project-Resurrected/pd2-resurrected/issues/3623)), as in PD2 (`0x10379990`).

## Anya (#1324)
Anya sells `upmp` and `fort` as PD2's Drehya does: `AnyaMin`/`AnyaMax` 1, no magic columns, price 200000 (`upmp`) and 15000 (`fort`). The vendor columns already equal PD2's `misc.txt`, so no table row changed.

## Class ear + map (PD2 rows 2186-2206, #1347)
A magic or rare map of Tier 1 to 4 (`m01`-`m32`) plus one invader ear (`ivez` Amazon, `ivea` Assassin, `iveb` Barbarian, `ived` Druid, `iven` Necromancer, `ives` Sorceress, `ivep` Paladin, `ivew` Warlock) gives the same map with the ear's mods, kept on top of its own (`useitem`). The recipe is gated on `treacherous` (stat 402, PD2 276) equal to 0, so a map takes one ear. Two refusal rows per ear name a normal map and a unique map. The unique rows cannot match: unique maps are `m33`-`m40` (`t5m`), which the unique refusal row stops, as PD2's does, so a unique map takes no ear. PD2 has no "corrupted ear" condition: the only gate is `treacherous`. core-events already reads `treacherous` and the ear-drop stats on a map ([ms4-area-map-stats](../research/maps/ms4-area-map-stats.md)), so this is table-only.

Every row adds the class ear drop (10), +50% drop bonus (`map-drop-bonus`) and `treacherous` = 1 Amazon, 2 Sorceress, 3 Necromancer, 4 Paladin, 5 Barbarian, 6 Druid, 7 Assassin and Warlock, then two more mods:
- Amazon: monster attack and cast speed +50 (`mon-cast-speed`), monster move speed +25 (`mon-speed`).
- Assassin: monster deadly strike +10, faster hit recovery +120 (`mon-deadly`, `mon-fhr`).
- Barbarian: monster damage +25%, crushing blow +20 (`mon-damage`, `mon-crush`).
- Druid: monster physical as fire +25 (`mon-phys-as-fire`), player max resists -5 (`res-all-max`).
- Necromancer: player life regen -100 (`regen`), monster physical as poison +50 (`mon-phys-as-pois`).
- Sorceress: monster physical as lightning +50 (`mon-phys-as-ltng`), player all resist -25 (`res-all`).
- Paladin: player damage reduction -5% (`red-dmg%`), monster attack rating +50% (`mon-tohit-pct`).
- Warlock ([#1712](https://github.com/BRODIABLO/Diablo/issues/1712)): monster physical as magic +8 (`mon-phys-as-extra-mag`), player attack and cast speed -10 (`map-play-swing-cast`). It adds +10 monster rarity (`map-glob-monsterrarity`) in place of a class ear drop.

`treacherous` saves in 3 bits (0 to 7), so the eighth ear cannot store 8; it stores 7, as the Assassin's. No reader tells the values apart: the recipes test 0, and core-events only tests that the stat is there. No Invader is a Warlock: each one drops the Warlock's ear instead of its own with a 1 in 8 chance (`plugin/common/invader_ear.h`).

Changes: the ear, Heroic and corrupt roll rows take PD2's `map`, so dungeon maps too (#3738); the refusal rows stop a normal map, and for an ear a unique one, so magic and rare maps take the recipe. PD2's stat names map to the Cartographer catalogue as in [map-affixes](map-affixes.md); `map_mon_att` (to-hit) is `mon-tohit-pct`.

## Not ported
The `isc` and gem drop-test rows and PD2's disabled rows are in the table with no `enabled` value. Listed in `docs/deviations.md`.
