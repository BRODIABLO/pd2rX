# Native map clear sizes (BRODIABLO/Diablo#1798)

The monsters of a full plain clear (no map affix, density 0), the champions, uniques and uniques' minions among them, and
the length of its clear path, for each map item m01 to
m40. The value line of [map notes](map-notes.md) takes them as data (`ClearTable`) and divides this map's experience per
tile by the mean of the plain T1-T3 maps. The mod holds the T1-T3 rows (`plugin/common/item_notes/map_clears.h`); a host
check fails when they differ from the table below.

```
py -3.12 tools/map_clear_sizes.py --game "<D2R install>" [--check]
```

The install is only read, for the stock DT1 tiles and `objpreset.txt` (toolkit `modkit/casc.py`; `MODKIT_CASCLIB` names the DLL). `--check`
exits 1 when the table below is out of date. `tools/tests/test_map_clear_sizes.py` runs without an install.

## Table

A layout is one of the DS1 files D2R picks from. "Monsters" and "Path tiles" are the mean over the layouts, "Range" the
lowest and highest. A map of several levels adds its levels. "Separate areas" counts the parts of the walk grid that
it does not join (the game can: see [expected error](#expected-error)): the fewest and most of the layouts. "Arrival rule" says whether the count leaves out the points near the level's
arrival point ([points the game refuses](#points-the-game-refuses)): "no" and "partly" maps may read high. "Champions",
"Uniques" (superuniques included) and "Unique minions" are means and part of "Monsters": the game pays more for them
([map notes](map-notes.md#champions-uniques-and-their-minions)).

<!-- table: tools/map_clear_sizes.py -->

| Map | Level name | Levels | Layouts | Monsters | Range | Path tiles | Range | Separate areas | Arrival rule | Champions | Uniques | Unique minions |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| m01 | Fall of Caldeum | 1 | 3 | 887 | 823-944 | 703 | 651-735 | 1-3 | yes | 23 | 31 | 141 |
| m02 | Throne Map | 1 | 3 | 1289 | 1170-1360 | 817 | 753-865 | 1 | yes | 25 | 33 | 148 |
| m03 | Ice Map | 1 | 3 | 1246 | 1065-1342 | 952 | 810-1046 | 1 | yes | 25 | 34 | 152 |
| m04 | Jungle Map | 1 | 3 | 1281 | 1172-1465 | 1240 | 1081-1403 | 1 | yes | 26 | 34 | 154 |
| m05 | Canyon Map | 1 | 3 | 1452 | 1390-1535 | 962 | 927-1031 | 1 | yes | 25 | 33 | 148 |
| m06 | Lava | 1 | 3 | 1613 | 1362-1954 | 1133 | 962-1332 | 1 | yes | 26 | 34 | 154 |
| m07 | River Of Blood | 1 | 4 | 1079 | 1051-1107 | 952 | 927-982 | 1 | yes | 26 | 34 | 154 |
| m08 | ArcaneMap | 1 | 2 | 1362 | 1362-1362 | 1036 | 1036-1036 | 1 | yes | 26 | 34 | 154 |
| m09 | Siege Map | 1 | 2 | 1180 | 1146-1214 | 1165 | 1155-1175 | 1 | yes | 26 | 34 | 154 |
| m10 | Ashen Plains | 1 | 3 | 1133 | 1088-1170 | 901 | 811-978 | 1 | yes | 24 | 32 | 142 |
| m11 | Desert Map | 1 | 1 | 1145 | 1145-1145 | 1052 | 1052-1052 | 1 | yes | 26 | 34 | 154 |
| m12 | Graveyard Map | 1 | 3 | 1668 | 1539-1774 | 1027 | 966-1077 | 1 | yes | 22 | 30 | 133 |
| m13 | Kurast | 1 | 3 | 1410 | 1381-1442 | 1062 | 1059-1066 | 1 | yes | 26 | 34 | 154 |
| m14 | Skovos Stronghold | 1 | 2 | 1071 | 1069-1073 | 900 | 899-901 | 1 | no | 25 | 33 | 149 |
| m15 | Pandemonium Citadel | 1 | 3 | 812 | 793-836 | 755 | 721-776 | 1 | yes | 22 | 29 | 132 |
| m16 | WestmarchMap | 1 | 3 | 1095 | 1027-1130 | 904 | 816-949 | 1 | yes | 25 | 33 | 150 |
| m17 | Sewers | 1 | 3 | 991 | 895-1080 | 887 | 844-930 | 1 | yes | 24 | 32 | 143 |
| m18 | Fortress Map | 1 | 3 | 1178 | 1110-1229 | 789 | 742-815 | 1 | yes | 24 | 32 | 145 |
| m19 | KyovashadMap | 1 | 2 | 1071 | 1060-1083 | 972 | 960-984 | 1 | yes | 24 | 32 | 146 |
| m20 | LibraryMap | 1 | 3 | 1040 | 1000-1095 | 1180 | 1165-1198 | 1 | yes | 25 | 33 | 149 |
| m21 | Ruined Cistern | 1 | 3 | 977 | 949-1001 | 808 | 784-826 | 1 | yes | 26 | 34 | 154 |
| m22 | CryptsMap | 1 | 3 | 1067 | 964-1155 | 1009 | 926-1084 | 3-4 | yes | 25 | 33 | 149 |
| m23 | Tomb Map | 1 | 4 | 1306 | 1260-1374 | 798 | 761-878 | 1 | yes | 26 | 34 | 154 |
| m24 | Lost Temple | 1 | 3 | 934 | 887-985 | 837 | 806-876 | 1 | yes | 23 | 30 | 135 |
| m25 | HallsOfTortureMap | 1 | 3 | 1404 | 1392-1424 | 1251 | 1228-1268 | 1 | yes | 26 | 34 | 154 |
| m26 | PoisonedWellMap | 1 | 3 | 1152 | 1130-1169 | 851 | 844-857 | 1 | no | 24 | 32 | 145 |
| m27 | Demon Road | 1 | 4 | 1059 | 1043-1080 | 925 | 921-931 | 1 | yes | 25 | 33 | 148 |
| m28 | DarkTempleMap | 1 | 3 | 1678 | 1621-1715 | 1088 | 1075-1095 | 1 | no | 26 | 34 | 154 |
| m29 | DescentMap | 1 | 4 | 1187 | 1151-1218 | 885 | 852-910 | 1 | yes | 26 | 34 | 154 |
| m30 | Torment Map | 2 | 3 | 2271 | 2221-2367 | 1463 | 1417-1542 | 2 | no | 34 | 46 | 206 |
| m31 | SanctuaryOfSinMap | 2 | 3 | 1536 | 1517-1547 | 1220 | 1181-1246 | 2 | partly | 44 | 59 | 266 |
| m32 | KanemithOutside | 2 | 1 | 1839 | 1839-1839 | 1169 | 1169-1169 | 5 | no | 48 | 64 | 288 |
| m33 | ZharLibraryMap | 4 | 1 | 1248 | 1248-1248 | 1449 | 1449-1449 | 6 | no | 57 | 76 | 343 |
| m34 | HellcavesMap | 2 | 1 | 2418 | 2418-2418 | 1719 | 1719-1719 | 3 | no | 51 | 69 | 309 |
| m35 | FallenGardensMap | 2 | 1 | 816 | 816-816 | 1186 | 1186-1186 | 4 | yes | 23 | 30 | 136 |
| m36 | ImperialPalaceMap | 2 | 1 | 805 | 805-805 | 1278 | 1278-1278 | 2 | yes | 23 | 31 | 139 |
| m37 | OuterVoidMap | 1 | 1 | 447 | 447-447 | 812 | 812-812 | 3 | yes | 21 | 27 | 123 |
| m38 | UrehCityMap | 2 | 1 | 860 | 860-860 | 1296 | 1296-1296 | 2 | no | 29 | 39 | 174 |
| m39 | DjinnsDomainMap | 3 | 1 | 1305 | 1305-1305 | 1456 | 1456-1456 | 15 | no | 42 | 57 | 255 |
| m40 | NaKrulAbyssMap | 1 | 2 | 1138 | 1114-1162 | 859 | 849-870 | 1 | yes | 0 | 0 | 0 |

<!-- end of table -->

## Sources

- `misc.txt`: the map items and their entry level (`len`); `native_area.h` `MultiLevels`: the other levels.
- `levels.txt`: `MonDen(H)`, `MonUMin(H)`, `MonUMax(H)`, `NumMon`, `nmon1-25`, `Position`, `WarpDist`.
- `monstats2.txt` (`SizeX`), the game's `objpreset.txt` and `objects.txt` (which DS1 object is a waypoint).
- `lvlprest.txt` (the level's first row: DS1 files, `Dt1Mask`, `Logicals`), `lvltypes.txt` (DT1 files), the DS1s and
  DT1s. Every native map is one preset, so `lvlmaze.txt` plays no part.
- `monstats.txt` (group and party sizes, `Rarity`, `sparsePopulate`), `monpreset.txt` and `superuniques.txt` (placed
  monsters).

## Monster model

As `D2GAME_PopulateRoom` rolls them (D2MOO `MonsterRegion.cpp`; D2R has the same `MonDen` test,
[area map stats](../research/maps/ms4-area-map-stats.md)). Only rooms of 8 x 8 cells that hold a walkable area count.
Each makes one roll per 3 x 3 sub-tiles of each of its spawn rectangles. Width and height are each divided by 3 and
rounded down before they are multiplied (D2R `0x50ae84`):

- `Logicals` 0: one rectangle, the whole room (169 rolls in a full room).
- `Logicals` 1: walls cut the room into regions, a region whose first cell has a blank floor is left out, and each region
  is covered by rectangles (D2MOO `DrlgDrlgLogic.cpp`). Empty cells inside a region are rolled too. Object walls (barrels,
  crates) are not told apart and cut like other walls.

A roll spawns a pack with `MonDen(H) + 1` chances in 100,000, if 20 random tries find an open point inside the rectangle
(never on its edge; [points the game refuses](#points-the-game-refuses)). A
pack is the `Rarity`-weighted mean pack of the `nmon` pool ([Groups and parties](#groups-and-parties)). `MonUMin` boss monsters, plus 6% of the other
packs up to `MonUMax`, are unique (1 + 3 to 6) or champion (2 to 4) packs. The two columns count boss monsters, not
packs (D2MOO `MonsterUnique.cpp`): a unique pack is one, a champion pack three. The champion share of 20% is assumed.
Six recorded clears (m09, m10, m11, m20, m22, m24) gave 14%; that would move no value of the line by
more than about 5% (level 98; 3% at 90). They held 6 to 22 champions, 32 to 39 uniques and 144 to 166 minions a map,
against 23 to 26, 30 to 34 and 135 to 154 here.
DS1 monsters are added ([which act](#the-act-of-a-ds1s-monsters)); a superunique whose `Stacks` is 0 is made once in a game, however often the DS1 holds it, and
in Hell brings 2 minions more than its `MinGrp` and `MaxGrp` ([superuniques](#superuniques-of-a-ds1)). Not
counted: monsters summoned or revived, events, and bosses the plugin adds without a DS1 object (a boss swapped for a placeholder keeps the placeholder's count).

### Groups and parties

**Every member of a group rolls its own party.** A pack holds group x (1 + party) monsters, not group + party. Read in
the captured game image of D2RLoader 1.4.2 (`image.bin`, SHA-256 `0f927de2...90bf376`; addresses are RVAs):

- The populator `0x50acf0` hands `MinGrp` and `MaxGrp` to the group maker `0x50b7e0` (call at `0x50b10f`). For the base
  classes `fallen1` (19) and `scarab1` (91) it hands over 1 and 1 (`0x50b09d`): one leader, whatever the columns say.
- `0x50b7e0` makes the leader (`0x50b88e`), then each other member in a loop (`0x50b9ce`), all with spawn flags `0x10`.
- All go through the monster maker `0x493cc0`. Its end tests flag `0x40` (`0x494469`) and, when it is clear, calls the
  party roll `0x4944c0` through D2RCore. So the roll is made for each monster made.
- `0x4944c0` needs `minion1`, rolls `PartyMin` to `PartyMax` and makes the minions with flag `0x40` (`0x494526`): a
  minion rolls no party. A unique's own minions carry it too (`0x49ebeb`), so a unique pack has no parties. A champion's
  companions do not; the model leaves their parties out (6 to 22 champions in the three clears that counted them).

The clears show the same. Monsters made together have consecutive unit ids. On m24, `fetishblowSpider` (group 2, party 2)
came in 28 runs of consecutive ids: 26 of exactly 6 and 2 of 12. A party per pack would give 4. On m10, `fetish3Ash`
(group 2-4, party 1-3) came in runs of 9.1 on average (packs made one after the other can merge), where a party per pack gives 5 and at most 7. Normal packs implied
by the kills, per rarity weight (boss packs left out):

| Type | Normal kills | Party once per pack | Party per member | The map's other types |
| --- | --- | --- | --- | --- |
| m10 `fetish3Ash` | 290 | 58 | 32 | 22 to 39 |
| m24 `fetishblowSpider` | 180 | 45 | 30 | 13 to 37 |

### Superuniques of a DS1

Read in the same image. The superunique maker looks at the row's `Stacks` (`0x499c53`): when it is 0 and the game's list of
made superuniques (game + `0x1d8`, tested at `0x499c6d`, set at `0x499d97`) already has it, nothing is made. It adds the
difficulty, 2 in Hell, to `MinGrp` and `MaxGrp` when neither is 0 (`0x49a051` to `0x49a06d`). No map of the table
holds such a superunique's object more than once. m08's 42 spires read as `Anodized Elite`, whose `Stacks` is 0, while
the ids went by the level's act.

### The act of a DS1's monsters

A DS1 names a placed monster by a number, a row of `monpreset.txt` within one act. **The act is the one in the DS1's own
header**, not the level's: the native maps' levels are all in act V, and most of their DS1s say another act.

This rests on the game code, and a recorded clear agrees. Read in the same image: the DS1 parser stores 0 (`0x3dfe26`),
then the header's fourth field for a version 8 or later file (`0x3dfe4a`), and gives that value, unchanged, to the
`monpreset` act lookup for each monster object (`0x3e0295`, `0x396f50`). The clear is m08's ([test clears](#expected-error)).

### Points the game refuses

Read in the same image:

- The point search `0x509cc0` makes 20 tries, as the model does. The group maker calls it with its warp test on
  (`0x50b7e0`), and it then refuses a point whose squared distance to a warp room's centre or to the level's arrival point
  is under `WarpDist` (`levels.txt`, 3000 on m11 and m24, 4500 on m10: 55 and 67 sub-tiles). With `Position` 0 the arrival
  point is the waypoint object (`0x3da650`, `0x3dad90`).
- The maker `0x493cc0` tests the monster's whole footprint against walls, objects, doors and other units (mask `0x3c01`
  at `0x364d50`): one sub-tile, a cross of 5 or a square of 9 for `SizeX` 1, 2 and 3.
- A footprint refusal costs one of the 20 tries. Each try asks the maker about its point with flag 1 and radius -1 (calls
  at `0x509fb7` and `0x509fe2`, through `0x492d60` and `0x492cf0`). With that radius the maker tests the one point
  (`0x493f13`), and with flag 1 it answers right after the test, before it makes a monster (`0x494271`). A refusal sends
  the search to its next try (`0x509fec`).

Inferred, not read: that a waypoint's room counts as a warp room. The model refuses around the waypoint's tile and its room's
centre, and knows no other warp room.

The model holds both rules. The footprint is tested on the walk grid (no objects placed at run time, no other units) and
weighed by the `Rarity` of the `nmon` pool's sizes. A type's `Rarity` is then cut by the share of its size's packs that
found room, so that the monsters follow the mix that survives. The footprint takes 0% to 6% off a map's random monsters.
The distance rule takes
1% to 5% more, 3% on the middle map. In the clears the nearest normal pack to the waypoint began 56 sub-tiles away on m11,
79 on m10 and 46 on m24, inside the 55 of its radius (the bot logs a monster when it sees it, so it may have moved).

**Where the arrival point is missing** the distance rule is left out, so the map may read up to about 5% high (the range
of the rule on the other maps; these maps' own share is unknown):

- m14, m26, m28, m32, m33, m34, m38, one level of m30 and one of m31: `Position` 1 finds the arrival point by a tile
  search that is not modelled.
- m39, and the other level of m30: `Position` 0, but the DS1 holds no waypoint. What the game takes then was not read.

### Which wall layer cuts

In D2MOO the fill stops at the wall tiles whose layer field is 1 (roofs and object walls excepted). Read against its DS1
loader, that is a DS1's second wall layer. The clears say otherwise, so the script takes the **first** wall layer. This
is a choice made from the measurements, not an established fact. Monsters on the measured layout, each rule with the
same boss count and both refusal rules:

| Map | Drawn floor, no cuts | First wall layer cuts (now) | Measured |
| --- | --- | --- | --- |
| m01 | 889 (+9%) | 823 (0%) | 819 |
| m10 | 1772 (+50%) | 1142 (-3%) | 1180 |
| m24 | 851 (-9%) | 985 (+6%) | 933 |
| m11 (`Logicals` 0: no cuts) | 1145 (+9%) | 1145 (+9%) | 1048 |

- The floor count is out: its errors run from -9% to +50%. The first layer's run from -3% to +9%.
- m10 tells the two apart clearly; on m01 and m24 both stay within 9%.
- m24 picked the rule and is no independent test of it. m10, cleared afterwards, is one, and it supports the rule.
- The second layer was dropped on m24, which it read 60% high with the older, smaller packs and without the refusal rules.

## Path model

One walkable point is taken in each walkable room, and the path is the minimum spanning tree that joins them by walking
distance over the sub-tile grid (4 directions), in tiles of 5 sub-tiles. It needs no entry point. A real clear walks back
and forth, clears a screen around the character and may teleport, so the number compares maps with each other; it is not
a distance a player walks. Links between separate areas are not counted, portals and the narrow gaps the walk grid closes
but the game leaves open (m22) alike.

## Expected error

Four maps were measured, each as a plain white clear brought to density 0:

| Map | Layout | `Logicals` | Model | Measured | Difference |
| --- | --- | --- | --- | --- | --- |
| m01 Fall of Caldeum | 0 of 3 | 1 | 823 | 819 (781 to 882, four clears) | 0% |
| m10 Ashen Plains | 2 of 3 | 1 | 1142 | 1180 (one clear) | -3% |
| m11 Desert Map | the only one | 0 | 1145 | 1048 (one clear) | +9% |
| m24 Lost Temple | 0 of 3 | 1 | 985 | 933 (one clear) | +6% |

- m01: all four clears ran on `caldeum.ds1` (88 of the 92 rooms the game counted fit it, against 52 and 60 for the other
  two); run `20261226-1538-map-clears`.
- m11 and m24: run `20261228-1798-map-clears`. The clear's rooms fit m11's DS1 on 142 of 143 and m24's
  `spider_dungeon1.ds1` on 115 of 115 (the other two layouts: 68 and 8).
- m10: run `20261229-1798-m10-clear`, Hell. The clear's rooms fit `ashenplains3.ds1` on 142 of 143 (the other two
  layouts: 51 and 43). 1179 monsters of the level's eight types and its boss.

**Chance.** The model's own random parts (the pack rolls, the type and size of each pack) give one clear a standard
deviation of about 5% to 6% of the count. m01's two white clears differed by 13%. The four maps now read 3% low to 9%
high, 3% on average: chance alone can make most of that, and four maps cannot show a smaller common error.

**What is left is the number of packs, not their size.** Normal kills divided by the pack size, plus the boss packs,
against the model's packs:

| Map | Packs implied by the kills | Packs without the refusal rules | With the footprint | With both (now) |
| --- | --- | --- | --- | --- |
| m10 | 309 | 306 | 305 | 297 (-4%) |
| m11 | 391 | 442 | 433 | 423 (+8%) |
| m24 | 242 | 281 | 276 | 265 (+10%) |

The two rules give 19 of m11's 51 missing packs and 16 of m24's 39. The rest is 1.4 to 1.6 standard deviations of the
number of packs (about the square root of the packs): chance can make it, and one clear per map cannot show whether
another rule is missing. Nothing is corrected by a constant.

**Against other maps** (judgement, not measurement):

| Maps | Expected error | Why |
| --- | --- | --- |
| m01 m10 m11 m24 | 15% | measured; chance of a single clear |
| `Logicals` 0: m02 m03 m05 m07 m08 m12 m15 m23 m25 m28 m29 m40 | 15% | m11's kind: the whole-room roll |
| m06 m09 m16 m19 m20 m21 m22 | 15% | the wall-layer rule moves them little from the floor count |
| m26 | at least 20% | cleared once and reads 20% above the clear; the cause is partly unknown |
| m04 m13 m14 m17 m18 m27 | 30% | the wall-layer rule moves them 14% to 25% from the floor count; one such map was cleared (m10) and fits |
| m34 m35 m36 m38 | 45% | the wall-layer rule moves them 24% to 45%, and they have two levels |
| m30 m31 m32 m33 m39 | 30% | several levels: portals, boss rooms, plugin spawns |
| m37 | 40% | its bosses come from the plugin's random sets |

These are not narrowed for the two refusal rules. A map without the [arrival rule](#points-the-game-refuses) leans high
inside its range.

`fallen1` and `scarab1` types (m04 m06 m18 m22 m23 m26 m33 m39 m40) rest mostly on the code: two such maps were cleared,
m22 (-6%) and m26 (+20%, both below).

**Paths.** The clears did not measure a walking route. The bot logged its positions and summed straight lines between
them, jumps included (teleports and `goto`), while it chased monsters and backtracked: 1809 tiles on m11 and 1564 on m24,
of which 910 and 841 were jumps over 8 tiles. The model says 1052 and 876. The two ratios between the maps agree
to about 4%, which is one pair and no error estimate.

Five maps were walked, each after a clear: a tour of every walkable room, nearest unreached room next, on foot
only.

| Map, layout | Rooms | Walked | Model | Walked / model | Same tour in 4 directions | That / model |
| --- | --- | --- | --- | --- | --- | --- |
| m10 `ashenplains3.ds1` | 143 | 1326 | 978 | 1.36 | 1417 | 1.45 |
| m09 `siege1.ds1` | 165 | 1526 | 1175 | 1.30 | 1836 | 1.56 |
| m20 `library_v2.ds1` | 166 | 1656 | 1177 | 1.41 | 1801 | 1.53 |
| m31 level 194 `sanctuaryofsin.ds1` | 141 | 1219 | 983 | 1.24 | 1366 | 1.39 |
| m31 level 195 `blackabyss.ds1` | 32 | 187 | 198 | 0.94 | 236 | 1.19 |
| m31, both levels | 173 | 1405 | 1181 | 1.19 | 1602 | 1.36 |
| m22 `royalcrypts.ds1` | 141 | 1202 | 926 | 1.30 | 1400 | 1.51 |

Lengths are in tiles. The walk moves at any angle and the model in 4 directions, so the two differ in measure as well as
in shape. m09 is the narrower of the two outdoor maps: 0.42 of each room is walkable, against 0.61 on m10's layout. m20
is the indoor one: one level of the Catacombs tile set, 0.49 of each room walkable. m31 is the one with two levels, joined
by the game's own stairs. m22 is the one whose walk grid is in separate areas. Runs `20261229-1798-m10-clear`,
`20261229-1798-second-walk-r2`, `20261229-1798-indoor-walk`, `20261229-1798-levels-walk` and `20261229-1798-areas-walk`;
every tour reached every room point of the model on foot, with no warp and none skipped. On
m31's level 195 the walk stalled four times, pressed again and planned around 18 sub-tiles. m10, m20, m31 and m22 were empty;
on m09 six flying monsters were still alive.

- **m22's separate areas are joined in the game.** The grid of `royalcrypts.ds1` splits level 193 into three areas 0.4
  tiles apart in three places, and the character walked through all three. So the tour crossed on foot (planned on the
  grid with those places opened; with them the model would read 945, and walked / model 1.27). Toured one area at a
  time on the unchanged grid: 894 against 743 (1.20), 72 against 81 (0.89) and 146 against 101 (1.44), together 1112
  against 926 (1.20). The other two layouts, and the separate areas of other maps, were not looked at in game.
- **The way between levels** is in no number above. The tour of level 194 ended beside the stairs, so the walk to them was
  1.7 tiles. That is this start and this order, not a measure of what a player walks to the stairs; the model leaves it out.
- **Sampling gaps** are joined by straight lines, so a walk may be longer than written: by up to about 1% on m09, 2% on
  m10, 3% on m20, 2% on m31 (all four gaps on level 194) and 1% on m22.
- **As an index**, the five maps read 1.19 to 1.41, so two maps can be up to about 18% apart (1.41 against 1.19), and
  about 15% in the 4-direction tours (1.56 against 1.36). With the sampling gaps, take up to about 22%. The four of one
  level are within 8%.
- **Small levels behave differently.** The levels and areas of under 20 rooms read 0.89 and 1.44 (m22) and the one of 32
  rooms 0.94 (m31 level 195), against 1.19 to 1.41 for whole maps.
- **As a distance**, the model is short by 16% to 29% of the walked tour (up to about 31% with the sampling gaps), or 26%
  to 36% of the 4-direction one. No factor is applied: five walks give a range, not an error distribution.
- **One tour is one order.** Calculated from five start rooms, the same rule gives 1248 to 1433 tiles on m10, 1756 to
  1872 on m09, 1687 to 1792 on m20, and on m31 1428 to 1518 on level 194 plus 215 to 235 on level 195 (4 directions), so
  part of each ratio is where the walk began.
- A tour of an emptied map is not a clear: nothing blocks the way and nothing draws the character back.

**`ClearTable` is filled** (`MapClears`) with the monsters, their kinds and the path tiles of all 29 T1-T3 maps: the
average needs every one. The value line does not follow the expected error above: it shows on every T1-T3 map but m14 and
m26 ([map notes](map-notes.md#which-maps-show-it)). Each value is a
mean over a map's layouts: the layout D2R picks is not known from the item. What a player sees in the value line (`x`,
this map's experience per tile against the plain T1-T3 mean):

- **Path part:** the five whole-map ratios lie 9% below to 7% above their mean (1.31). Separate areas do not change that
  for m22, whose areas the game joins.
- **Count part:** the table above, 15% for most maps, 30% to 45% for those with several levels or a large wall-layer effect.
- **Kinds part:** champions, uniques and their minions give about half of a clear's experience, and their number hardly
  differs between maps (`MonUMin` and `MonUMax` are the same), so an error in the count of normal packs weighs about half.
  If their experience were 20% lower or 25% higher, no value would move by more than 3% at level 90 or 5% at 98.
- **Together** (judgement, the two added in quadrature, the count part at its full weight): about 17% on a 15% map, so a line reading `~1.2x` stands for
  roughly `1.0x` to `1.4x`; about 31% on a 30% map and 46% on a 45% map, where `~1.2x` does not tell whether the map is
  better or worse than the mean.

So on its own the model ranks maps that differ by a quarter or more, among the 15% maps. A 30% map that shows the line
does so because a second, independent model (the filter's) agrees within 20%, which makes a large error unlikely and
proves none; m14 does not agree and shows none.

- Counts: with a party for each group member and the two refusal rules the four clears above read m01 0%, m10 -3%,
  m11 +9% and m24 +6%. Still open: whether m11 and m24 hold fewer packs than the model by chance or by a rule not yet
  read, and the arrival point of the maps marked "no" or "partly". The m31 clear is not a count: that map had +104%
  monster density.
- Not walked: the other maps of several levels (m30, m32 to m36, m38, m39), and m01 and m37, whose separate areas may or
  may not be joined in the game.
- m31's level 194 has no arrival point the model knows. That affects its monster count, not its path.

Test clears of 2026-12-29 and 2026-12-30 (run `20261229-1798-test-clears`, plain maps, one player, Hell, character level
90, nothing left alive on any). One clear is one sample: the model's chance is about 5% to 6% of the count. "Value" is the
measured experience, without the character's +10%, over the model's path and T1-T3 mean: the path was not measured.

| Map | Killed | Model | Experience (millions) | Model | Value: clear | Ours | Filter | Nearer |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| m25 | 1454 | 1404 | 8.41 | 7.73 | 1.07 | 0.99 | 1.22 | ours |
| m26 | 961 | 1152 | 3.12 | 5.16 | 0.59 | 0.97 | 0.74 | the filter |
| m08 | 1376 | 1362 | 6.48 | 6.51 | 1.00 | 1.00 | 0.87 | ours |

On all three the killed monsters pay what our experience rule says (0.99 to 1.00), so the differences are in the monsters.

- **m25**: the count leaves out 250 units that are not of the packs: 231 hydras, caged barbarians, portals and a hireling.
- **m26**: far below the model, more than chance explains, and below the filter too. 149 of the 961 are the crow nests'
  `foulcrowNoRewardPoisonedWell`, which pay nothing, so about 810 paying monsters stand against 1152. One known fault of
  the model points that way: this map's arrival point is unknown (its count may read high). The value line counts the
  minion parties, here the cheap Fallen of each Fallen Shaman, and still reads 31% over the filter's. The rest of the gap
  has no known cause.
- **m08**: by the [header's act](#the-act-of-a-ds1s-monsters) the 42 objects are `lightningspire`, not Anodized Elite,
  and the last one is `ArcaneBoss`. The clear shows it: no superunique, the ArcaneBoss and nine spires, each on its
  object's spot of `arcanemap.ds1`. **Why the other 33 spires did not stand is unknown**: all 42 spots are walkable on
  both layouts, and the spawn of a placed monster was not read. The model counts all 42. The 140 `doomknight1Arcane` are
  the minions of the pool's `doomknightArcane`, which the model counts.

### What the header's act changed

Before BRODIABLO/Diablo#2087 the script read the level's act, and the value line left minion parties out of its mean
experience. Monsters of each map whose count changed: m06 +1, m07 -2, m08 +33, m12 -6, m13 -6, m14 +1, m15 -8, m17 -5,
m20 -2, m22 -2, m24 -7, m30 -23, m31 -6, m33 -2, m34 -8, m37 -12, m38 -52. Some other maps changed only in their kinds.

Each T1-T3 map whose `at Level` line reads differently at some character level, plain map, no own bonus experience.
The tier mean that every value divides by fell about 3% at level 90, so maps moved whose monsters did not change. m30 to
m40 show no line.

| Map | Level 90 | Level 98 | Levels whose text changed |
| --- | --- | --- | --- |
| m01 | 1.3 | 0.9 to 1.0 | 96, 98 |
| m02 | 1.2 to 1.1 | 1.0 | 80-92, 94-96 |
| m03 | 0.9 to 1.0 | 0.6 | 80-92, 94 |
| m04 | 0.8 | 0.5 | 93 |
| m05 | 0.9 | 0.7 | 94-96 |
| m08 | 1.0 | 0.9 | 93, 96 |
| m09 | 0.9 | 1.3 | 80-88, 94, 96 |
| m11 | 0.9 | 1.3 | 97 |
| m12 | 0.8 | 1.0 to 1.1 | 93, 98 |
| m13 | 1.1 to 1.0 | 0.7 to 0.6 | 80-93, 95-96, 98 |
| m14 | 1.1 to no line | 1.7 to no line | 80-98 |
| m15 | 1.3 to 1.2 | 1.4 to 1.3 | 80-92, 94-95, 97-98 |
| m18 | 1.1 to 1.0 | 1.6 to 1.5 | 80-92, 96-98 |
| m20 | 0.8 | 0.5 to 0.6 | 98 |
| m21 | 1.0 | 1.0 to 1.1 | 93-95, 98 |
| m22 | 0.8 to 0.9 | 1.3 | 80-92, 94, 96 |
| m23 | 1.0 | 0.6 | 95-96 |
| m24 | 1.2 to 1.1 | 0.8 | 80-92, 94-95 |
| m25 | 1.0 | 0.8 to 0.9 | 95, 97-98 |
| m28 | 1.2 to 1.3 | 0.9 to 1.0 | 80-92, 97-98 |
| m29 | 1.1 to 1.2 | 1.1 | 80-92, 94 |

The first line (`x Experience`) changes where a map's share of champion and unique packs changed (m08, m12, m13, m15,
m22, m24) and on a map with an added-monster roll.

Later clears:

- **m20** (run `20261229-1798-indoor-walk`): 1031 kills, 0 left, `library_v2.ds1`; the model (1002) reads -3%.
- **m22** (run `20261229-1798-areas-walk`): 1029 kills, 0 left, `royalcrypts.ds1`; the model (966) reads -6%.
- **m33** (Zhar's Sanctum): only its first level is placed monsters only (`NumMon` 0, one DS1 monster, plus the plugin's
  bosses). Its other three levels roll packs as usual, so it needs no clear of its own for the count.
- **m37** (Outer Void): random packs plus three placed monsters (superuniques in the table, hydras by the DS1's own act); the plugin's random bosses are a few monsters in
  about 500, so they change the count little. Their experience is the value line's question, not this table's.
