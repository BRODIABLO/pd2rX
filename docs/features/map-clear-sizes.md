# Native map clear sizes (BRODIABLO/Diablo#1798)

The monsters of a full plain clear (no map affix, density 0) and the length of its clear path, for each map item m01 to
m40. The value line of [map notes](map-notes.md) takes both as data (`ClearTable`) and divides this map's experience per
tile by the mean of the plain T1-T3 maps. This is a record: nothing in the mod reads it yet.

```
py -3.12 tools/map_clear_sizes.py --game "<D2R install>" [--check]
```

The install is only read, for the stock DT1 tiles (toolkit `modkit/casc.py`; `MODKIT_CASCLIB` names the DLL). `--check`
exits 1 when the table below is out of date. `tools/tests/test_map_clear_sizes.py` runs without an install.

## Table

A layout is one of the DS1 files D2R picks from. "Monsters" and "Path tiles" are the mean over the layouts, "Range" the
lowest and highest. A map of several levels adds its levels. "Separate areas" counts the walkable parts that no walk
joins: the fewest and most of the layouts.

<!-- table: tools/map_clear_sizes.py -->

| Map | Level name | Levels | Layouts | Monsters | Range | Path tiles | Range | Separate areas |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| m01 | Fall of Caldeum | 1 | 3 | 960 | 900-1023 | 703 | 651-735 | 1-3 |
| m02 | Throne Map | 1 | 3 | 1218 | 1099-1294 | 817 | 753-865 | 1 |
| m03 | Ice Map | 1 | 3 | 1367 | 1181-1474 | 952 | 810-1046 | 1 |
| m04 | Jungle Map | 1 | 3 | 1497 | 1367-1704 | 1240 | 1081-1403 | 1 |
| m05 | Canyon Map | 1 | 3 | 1299 | 1242-1371 | 962 | 927-1031 | 1 |
| m06 | Lava | 1 | 3 | 1872 | 1559-2297 | 1133 | 962-1332 | 1 |
| m07 | River Of Blood | 1 | 4 | 1130 | 1107-1148 | 952 | 927-982 | 1 |
| m08 | ArcaneMap | 1 | 2 | 1651 | 1651-1651 | 1036 | 1036-1036 | 1 |
| m09 | Siege Map | 1 | 2 | 1262 | 1232-1291 | 1165 | 1155-1175 | 1 |
| m10 | Ashen Plains | 1 | 3 | 1089 | 1050-1123 | 901 | 811-978 | 1 |
| m11 | Desert Map | 1 | 1 | 1217 | 1217-1217 | 1052 | 1052-1052 | 1 |
| m12 | Graveyard Map | 1 | 3 | 1787 | 1656-1887 | 1027 | 966-1077 | 1 |
| m13 | Kurast | 1 | 3 | 1468 | 1441-1508 | 1062 | 1059-1066 | 1 |
| m14 | Skovos Stronghold | 1 | 2 | 1137 | 1136-1138 | 900 | 899-901 | 1 |
| m15 | Pandemonium Citadel | 1 | 3 | 837 | 808-864 | 755 | 721-776 | 1 |
| m16 | WestmarchMap | 1 | 3 | 1139 | 1056-1181 | 904 | 816-949 | 1 |
| m17 | Sewers | 1 | 3 | 1003 | 925-1098 | 887 | 844-930 | 1 |
| m18 | Fortress Map | 1 | 3 | 1422 | 1345-1466 | 789 | 742-815 | 1 |
| m19 | KyovashadMap | 1 | 2 | 1176 | 1165-1187 | 972 | 960-984 | 1 |
| m20 | LibraryMap | 1 | 3 | 1153 | 1129-1185 | 1180 | 1165-1198 | 1 |
| m21 | Ruined Cistern | 1 | 3 | 1031 | 1002-1056 | 808 | 784-826 | 1 |
| m22 | CryptsMap | 1 | 3 | 1222 | 1102-1319 | 1009 | 926-1084 | 3-4 |
| m23 | Tomb Map | 1 | 4 | 1613 | 1573-1687 | 798 | 761-878 | 1 |
| m24 | Lost Temple | 1 | 3 | 965 | 913-1028 | 837 | 806-876 | 1 |
| m25 | HallsOfTortureMap | 1 | 3 | 1533 | 1514-1557 | 1251 | 1228-1268 | 1 |
| m26 | PoisonedWellMap | 1 | 3 | 1171 | 1148-1188 | 851 | 844-857 | 1 |
| m27 | Demon Road | 1 | 4 | 1131 | 1120-1149 | 925 | 921-931 | 1 |
| m28 | DarkTempleMap | 1 | 3 | 1760 | 1709-1793 | 1088 | 1075-1095 | 1 |
| m29 | DescentMap | 1 | 4 | 1288 | 1256-1310 | 885 | 852-910 | 1 |
| m30 | Torment Map | 2 | 3 | 2428 | 2379-2525 | 1463 | 1417-1542 | 2 |
| m31 | SanctuaryOfSinMap | 2 | 3 | 1673 | 1660-1681 | 1220 | 1181-1246 | 2 |
| m32 | KanemithOutside | 2 | 1 | 1960 | 1960-1960 | 1169 | 1169-1169 | 5 |
| m33 | ZharLibraryMap | 4 | 1 | 1347 | 1347-1347 | 1449 | 1449-1449 | 6 |
| m34 | HellcavesMap | 2 | 1 | 2540 | 2540-2540 | 1719 | 1719-1719 | 3 |
| m35 | FallenGardensMap | 2 | 1 | 887 | 887-887 | 1186 | 1186-1186 | 4 |
| m36 | ImperialPalaceMap | 2 | 1 | 874 | 874-874 | 1278 | 1278-1278 | 2 |
| m37 | OuterVoidMap | 1 | 1 | 496 | 496-496 | 812 | 812-812 | 3 |
| m38 | UrehCityMap | 2 | 1 | 947 | 947-947 | 1296 | 1296-1296 | 2 |
| m39 | DjinnsDomainMap | 3 | 1 | 1448 | 1448-1448 | 1456 | 1456-1456 | 15 |
| m40 | NaKrulAbyssMap | 1 | 2 | 1452 | 1451-1454 | 859 | 849-870 | 1 |

<!-- end of table -->

## Sources

- `misc.txt`: the map items and their entry level (`len`); `native_area.h` `MultiLevels`: the other levels.
- `levels.txt`: `MonDen(H)`, `MonUMin(H)`, `MonUMax(H)`, `NumMon`, `nmon1-25`.
- `lvlprest.txt` (the level's first row: DS1 files, `Dt1Mask`, `Logicals`), `lvltypes.txt` (DT1 files), the DS1s and
  DT1s. Every native map is one preset, so `lvlmaze.txt` plays no part.
- `monstats.txt` (group and party sizes, `Rarity`, `sparsePopulate`), `monpreset.txt` and `superuniques.txt` (placed
  monsters).

## Monster model

As `D2GAME_PopulateRoom` rolls them (D2MOO `MonsterRegion.cpp`; D2R has the same `MonDen` test,
[area map stats](../research/maps/ms4-area-map-stats.md)). Only rooms of 8 x 8 cells that hold a walkable area count.
Each makes one roll per 3 x 3 sub-tiles of each of its spawn rectangles, the remainder of each rectangle lost:

- `Logicals` 0: one rectangle, the whole room (173 rolls in a full room).
- `Logicals` 1: walls cut the room into regions, a region whose first cell has a blank floor is left out, and each region
  is covered by rectangles (D2MOO `DrlgDrlgLogic.cpp`). Empty cells inside a region are rolled too. Object walls (barrels,
  crates) are not told apart and cut like other walls.

A roll spawns a pack with `MonDen(H) + 1` chances in 100,000, if 20 random tries find a free point in the rectangle. A
pack is the `Rarity`-weighted mean group and party of the `nmon` pool. `MonUMin` boss monsters, plus 6% of the other
packs up to `MonUMax`, are unique (1 + 3 to 6) or champion (2 to 4) packs. The two columns count boss monsters, not
packs (D2MOO `MonsterUnique.cpp`): a unique pack is one, a champion pack three. The champion share of 20% is assumed.
DS1 monsters are added. Not counted: monsters summoned or revived, events, and bosses the plugin adds without a DS1
object (a boss swapped for a placeholder keeps the placeholder's count).

### Which wall layer cuts

In D2MOO the fill stops at the wall tiles whose layer field is 1 (roofs and object walls excepted). Read against its DS1
loader, that is a DS1's second wall layer. The clears say otherwise, so the script takes the **first** wall layer. This
is a choice made from the measurements, not an established fact. Monsters on the measured layout, each rule with the
same boss count:

| Map | Drawn floor, no cuts (the record before) | First wall layer cuts (now) | Second wall layer cuts | Measured |
| --- | --- | --- | --- | --- |
| m01 | 947 | 900 | 880 | 819 |
| m24 | 836 | 1028 | 1496 | 933 |
| m11 (`Logicals` 0: no cuts) | 1217 | 1217 | 1217 | 1048 |

- The second layer is out: it reads m24 60% high, against 7% to 16% on m01 and m11.
- The first layer reads all three maps 10% to 16% high, one common error. The floor count reads m01 16% high and m24 10%
  low, which no common factor mends.
- m24 therefore picked the rule and is no independent test of it. m01 barely tells the three apart.
- m10, cleared afterwards, chose nothing: the first layer reads it 7% low ([Expected error](#expected-error)).

## Path model

One walkable point is taken in each walkable room, and the path is the minimum spanning tree that joins them by walking
distance over the sub-tile grid (4 directions), in tiles of 5 sub-tiles. It needs no entry point. A real clear walks back
and forth, clears a screen around the character and may teleport, so the number compares maps with each other; it is not
a distance a player walks. Links between separate areas (portals) are not counted.

## Expected error

Four maps were measured, each as a plain white clear brought to density 0:

| Map | Layout | `Logicals` | Model | Measured | Difference |
| --- | --- | --- | --- | --- | --- |
| m01 Fall of Caldeum | 0 of 3 | 1 | 900 | 819 (781 to 882, four clears) | +10% |
| m10 Ashen Plains | 2 of 3 | 1 | 1095 | 1180 (one clear) | -7% |
| m11 Desert Map | the only one | 0 | 1217 | 1048 (one clear) | +16% |
| m24 Lost Temple | 0 of 3 | 1 | 1028 | 933 (one clear) | +10% |

- m01: all four clears ran on `caldeum.ds1` (88 of the 92 rooms the game counted fit it, against 52 and 60 for the other
  two); run `20261226-1538-map-clears`.
- m11 and m24: run `20261228-1798-map-clears`. The clear's rooms fit m11's DS1 on 142 of 143 and m24's
  `spider_dungeon1.ds1` on 115 of 115 (the other two layouts: 68 and 8).
- m10: run `20261229-1798-m10-clear`, Hell. The clear's rooms fit `ashenplains3.ds1` on 142 of 143 (the other two
  layouts: 51 and 43). 1179 monsters of the level's eight types and its boss.

**Chance.** The model's own random parts (the pack rolls, the type and size of each pack) give one clear a standard
deviation of about 5% to 6% of the count. m01's two white clears differed by 13%. m01, m11 and m24 lie within 4% of
their mean, +12%. m10 lies 19 points under it, more than chance explains: the error is **not one common factor**, so it
does not cancel in the value line. Its cause is not found. Nothing is corrected.

**Against other maps** (judgement, not measurement):

| Maps | Expected error | Why |
| --- | --- | --- |
| m01 m10 m11 m24 | 10% | measured; chance of a single clear |
| `Logicals` 0: m02 m03 m05 m07 m08 m12 m15 m23 m25 m28 m29 m40 | 15% | m11's kind: the whole-room roll |
| m06 m09 m16 m19 m20 m21 m22 m26 | 15% | the two model changes move them under 9% from the record before |
| m04 m13 m14 m17 m18 m27 | 30% | the two model changes move them 12% to 28% from the record before; the one clear that tested the cuts on such a map (m10) did not confirm them |
| m34 m35 m36 m38 | 45% | the changes move them 23% to 44%, and they have two levels |
| m30 m31 m32 m33 m39 | 30% | several levels: portals, boss rooms, plugin spawns |
| m37 | 40% | its bosses come from the plugin's random sets |

**Paths.** The clears did not measure a walking route. The bot logged its positions and summed straight lines between
them, jumps included (teleports and `goto`), while it chased monsters and backtracked: 1809 tiles on m11 and 1564 on m24,
of which 910 and 841 were jumps over 8 tiles. The model says 1052 and 876. The two ratios between the maps agree
within 4%, which is one pair and no error estimate.

One route was walked, on m10's `ashenplains3.ds1` after its clear: a tour of the 143 walkable rooms, nearest unreached
room next, on foot only. It is **1326 tiles** against the model's 978 for that layout, **1.36 times** as long. A tour of
the emptied map is not a clear: nothing blocks the way and nothing draws the character back. It is one walk on one
layout, so the path error of every map stays unknown.

**`ClearTable`: do not fill it yet.**

- Counts: the m10 clear did **not confirm** the wall-layer rule. Written before the run: about 940 to 1000 kills
  confirms it, about 1150 or more the old floor count. It measured 1180. The floor count's 1335 to 1672 for m10 is 13% to
  42% above that, so neither rule explains all four maps. The difference is to be explained before the counts are used.
- Paths: one walk (above). The model's spanning tree stays an index that compares maps, not a walking distance.

Later clears:

- **m33** (Zhar's Sanctum): only its first level is placed monsters only (`NumMon` 0, one DS1 monster, plus the plugin's
  bosses). Its other three levels roll packs as usual, so it needs no clear of its own for the count.
- **m37** (Outer Void): random packs plus three placed superuniques; the plugin's random bosses are a few monsters in
  about 500, so they change the count little. Their experience is the value line's question, not this table's.
