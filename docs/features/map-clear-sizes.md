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
| m01 | Fall of Caldeum | 1 | 3 | 938 | 878-1000 | 703 | 651-735 | 1-3 |
| m02 | Throne Map | 1 | 3 | 1368 | 1232-1456 | 817 | 753-865 | 1 |
| m03 | Ice Map | 1 | 3 | 1337 | 1155-1442 | 952 | 810-1046 | 1 |
| m04 | Jungle Map | 1 | 3 | 1360 | 1244-1545 | 1240 | 1081-1403 | 1 |
| m05 | Canyon Map | 1 | 3 | 1569 | 1498-1660 | 962 | 927-1031 | 1 |
| m06 | Lava | 1 | 3 | 1730 | 1443-2119 | 1133 | 962-1332 | 1 |
| m07 | River Of Blood | 1 | 4 | 1170 | 1146-1189 | 952 | 927-982 | 1 |
| m08 | ArcaneMap | 1 | 2 | 1670 | 1670-1670 | 1036 | 1036-1036 | 1 |
| m09 | Siege Map | 1 | 2 | 1232 | 1203-1260 | 1165 | 1155-1175 | 1 |
| m10 | Ashen Plains | 1 | 3 | 1171 | 1124-1215 | 901 | 811-978 | 1 |
| m11 | Desert Map | 1 | 1 | 1191 | 1191-1191 | 1052 | 1052-1052 | 1 |
| m12 | Graveyard Map | 1 | 3 | 1745 | 1616-1842 | 1027 | 966-1077 | 1 |
| m13 | Kurast | 1 | 3 | 1466 | 1440-1508 | 1062 | 1059-1066 | 1 |
| m14 | Skovos Stronghold | 1 | 2 | 1094 | 1093-1094 | 900 | 899-901 | 1 |
| m15 | Pandemonium Citadel | 1 | 3 | 865 | 835-894 | 755 | 721-776 | 1 |
| m16 | WestmarchMap | 1 | 3 | 1156 | 1070-1199 | 904 | 816-949 | 1 |
| m17 | Sewers | 1 | 3 | 1053 | 967-1156 | 887 | 844-930 | 1 |
| m18 | Fortress Map | 1 | 3 | 1240 | 1174-1275 | 789 | 742-815 | 1 |
| m19 | KyovashadMap | 1 | 2 | 1136 | 1125-1146 | 972 | 960-984 | 1 |
| m20 | LibraryMap | 1 | 3 | 1101 | 1076-1135 | 1180 | 1165-1198 | 1 |
| m21 | Ruined Cistern | 1 | 3 | 1010 | 982-1034 | 808 | 784-826 | 1 |
| m22 | CryptsMap | 1 | 3 | 1119 | 1008-1209 | 1009 | 926-1084 | 3-4 |
| m23 | Tomb Map | 1 | 4 | 1392 | 1358-1454 | 798 | 761-878 | 1 |
| m24 | Lost Temple | 1 | 3 | 980 | 920-1046 | 837 | 806-876 | 1 |
| m25 | HallsOfTortureMap | 1 | 3 | 1500 | 1482-1524 | 1251 | 1228-1268 | 1 |
| m26 | PoisonedWellMap | 1 | 3 | 1188 | 1164-1205 | 851 | 844-857 | 1 |
| m27 | Demon Road | 1 | 4 | 1101 | 1091-1117 | 925 | 921-931 | 1 |
| m28 | DarkTempleMap | 1 | 3 | 1721 | 1672-1754 | 1088 | 1075-1095 | 1 |
| m29 | DescentMap | 1 | 4 | 1261 | 1229-1282 | 885 | 852-910 | 1 |
| m30 | Torment Map | 2 | 3 | 2376 | 2328-2471 | 1463 | 1417-1542 | 2 |
| m31 | SanctuaryOfSinMap | 2 | 3 | 1614 | 1600-1624 | 1220 | 1181-1246 | 2 |
| m32 | KanemithOutside | 2 | 1 | 1917 | 1917-1917 | 1169 | 1169-1169 | 5 |
| m33 | ZharLibraryMap | 4 | 1 | 1273 | 1273-1273 | 1449 | 1449-1449 | 6 |
| m34 | HellcavesMap | 2 | 1 | 2484 | 2484-2484 | 1719 | 1719-1719 | 3 |
| m35 | FallenGardensMap | 2 | 1 | 854 | 854-854 | 1186 | 1186-1186 | 4 |
| m36 | ImperialPalaceMap | 2 | 1 | 834 | 834-834 | 1278 | 1278-1278 | 2 |
| m37 | OuterVoidMap | 1 | 1 | 487 | 487-487 | 812 | 812-812 | 3 |
| m38 | UrehCityMap | 2 | 1 | 923 | 923-923 | 1296 | 1296-1296 | 2 |
| m39 | DjinnsDomainMap | 3 | 1 | 1380 | 1380-1380 | 1456 | 1456-1456 | 15 |
| m40 | NaKrulAbyssMap | 1 | 2 | 1264 | 1263-1265 | 859 | 849-870 | 1 |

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
Each makes one roll per 3 x 3 sub-tiles of each of its spawn rectangles. Width and height are each divided by 3 and
rounded down before they are multiplied (D2R `0x50ae84`):

- `Logicals` 0: one rectangle, the whole room (169 rolls in a full room).
- `Logicals` 1: walls cut the room into regions, a region whose first cell has a blank floor is left out, and each region
  is covered by rectangles (D2MOO `DrlgDrlgLogic.cpp`). Empty cells inside a region are rolled too. Object walls (barrels,
  crates) are not told apart and cut like other walls.

A roll spawns a pack with `MonDen(H) + 1` chances in 100,000, if 20 random tries find a free point in the rectangle. A
pack is the `Rarity`-weighted mean pack of the `nmon` pool ([Groups and parties](#groups-and-parties)). `MonUMin` boss monsters, plus 6% of the other
packs up to `MonUMax`, are unique (1 + 3 to 6) or champion (2 to 4) packs. The two columns count boss monsters, not
packs (D2MOO `MonsterUnique.cpp`): a unique pack is one, a champion pack three. The champion share of 20% is assumed.
DS1 monsters are added. Not counted: monsters summoned or revived, events, and bosses the plugin adds without a DS1
object (a boss swapped for a placeholder keeps the placeholder's count).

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

### Which wall layer cuts

In D2MOO the fill stops at the wall tiles whose layer field is 1 (roofs and object walls excepted). Read against its DS1
loader, that is a DS1's second wall layer. The clears say otherwise, so the script takes the **first** wall layer. This
is a choice made from the measurements, not an established fact. Monsters on the measured layout, each rule with the
same boss count:

| Map | Drawn floor, no cuts | First wall layer cuts (now) | Measured |
| --- | --- | --- | --- |
| m01 | 947 (+16%) | 878 (+7%) | 819 |
| m10 | 1838 (+56%) | 1176 (0%) | 1180 |
| m24 | 885 (-5%) | 1046 (+12%) | 933 |
| m11 (`Logicals` 0: no cuts) | 1191 (+14%) | 1191 (+14%) | 1048 |

- The floor count is out: its errors run from -5% to +56%. The first layer's run from 0% to +14%.
- m24 picked the rule and is no independent test of it. m10, cleared afterwards, is one, and it supports the rule.
- The second layer was dropped on m24, which it read 60% high with the older, smaller packs. Larger packs only add to that.

## Path model

One walkable point is taken in each walkable room, and the path is the minimum spanning tree that joins them by walking
distance over the sub-tile grid (4 directions), in tiles of 5 sub-tiles. It needs no entry point. A real clear walks back
and forth, clears a screen around the character and may teleport, so the number compares maps with each other; it is not
a distance a player walks. Links between separate areas (portals) are not counted.

## Expected error

Four maps were measured, each as a plain white clear brought to density 0:

| Map | Layout | `Logicals` | Model | Measured | Difference |
| --- | --- | --- | --- | --- | --- |
| m01 Fall of Caldeum | 0 of 3 | 1 | 878 | 819 (781 to 882, four clears) | +7% |
| m10 Ashen Plains | 2 of 3 | 1 | 1176 | 1180 (one clear) | 0% |
| m11 Desert Map | the only one | 0 | 1191 | 1048 (one clear) | +14% |
| m24 Lost Temple | 0 of 3 | 1 | 1046 | 933 (one clear) | +12% |

- m01: all four clears ran on `caldeum.ds1` (88 of the 92 rooms the game counted fit it, against 52 and 60 for the other
  two); run `20261226-1538-map-clears`.
- m11 and m24: run `20261228-1798-map-clears`. The clear's rooms fit m11's DS1 on 142 of 143 and m24's
  `spider_dungeon1.ds1` on 115 of 115 (the other two layouts: 68 and 8).
- m10: run `20261229-1798-m10-clear`, Hell. The clear's rooms fit `ashenplains3.ds1` on 142 of 143 (the other two
  layouts: 51 and 43). 1179 monsters of the level's eight types and its boss.

**Chance.** The model's own random parts (the pack rolls, the type and size of each pack) give one clear a standard
deviation of about 5% to 6% of the count. m01's two white clears differed by 13%. The four maps now read 0% to 14% high,
8% on average, and lie within 9 points of it: one common error with chance on top would look like this, but four maps do
not prove it.

**What is left is the number of packs, not their size.** Normal kills divided by the pack size, plus the boss packs,
against the model's packs:

| Map | Packs implied by the kills | Packs in the model |
| --- | --- | --- |
| m10 | 309 | 306 |
| m11 | 391 | 442 |
| m24 | 242 | 281 |

**Points the game refuses.** Read in the same image; the model does not hold these two rules yet:

- The point search `0x509cc0` makes 20 tries, as the model does. The group maker calls it with its warp test on
  (`0x50b7e0`), and it then refuses a point whose squared distance to a warp room's centre or to the level's arrival point
  is under `WarpDist` (`levels.txt`, 3000 on m11 and m24, 4500 on m10: 55 and 67 sub-tiles). With `Position` 0 the arrival
  point is the waypoint object (`0x3da650`, `0x3dad90`). In the clears the nearest normal pack to it began 56 sub-tiles
  away on m11, 79 on m10 and 46 on m24 (the bot logs a monster when it sees it, so it may have moved).
- The maker `0x493cc0` tests the monster's whole footprint against walls, objects, doors and other units (mask `0x3c01`
  at `0x364d50`): one sub-tile, a cross of 5 or a square of 9 for `SizeX` 1, 2 and 3. The model tests one sub-tile.

Counted on the cleared layouts (that a waypoint's room also counts as a warp room is inferred, not read):

| Map | Packs implied by the kills | Model now | With the footprint | With footprint and `WarpDist` |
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
| m06 m09 m16 m19 m20 m21 m22 m26 | 15% | the wall-layer rule moves them little from the floor count |
| m04 m13 m14 m17 m18 m27 | 30% | the wall-layer rule moves them 12% to 28% from the floor count; one such map was cleared (m10) and fits |
| m34 m35 m36 m38 | 45% | the wall-layer rule moves them 23% to 44%, and they have two levels |
| m30 m31 m32 m33 m39 | 30% | several levels: portals, boss rooms, plugin spawns |
| m37 | 40% | its bosses come from the plugin's random sets |

`fallen1` and `scarab1` types (m04 m06 m18 m22 m23 m26 m33 m39 m40) rest on the code alone: no such map was cleared.

**Paths.** The clears did not measure a walking route. The bot logged its positions and summed straight lines between
them, jumps included (teleports and `goto`), while it chased monsters and backtracked: 1809 tiles on m11 and 1564 on m24,
of which 910 and 841 were jumps over 8 tiles. The model says 1052 and 876. The two ratios between the maps agree
within 4%, which is one pair and no error estimate.

One route was walked, on m10's `ashenplains3.ds1` after its clear: a tour of the 143 walkable rooms, nearest unreached
room next, on foot only. It is **1326 tiles**, moving at any angle. The model's 978 for that layout is a spanning tree in
4 directions, so the two differ in shape and in measure: the same tour counted in 4 directions is 1417 tiles, **1.45
times** the tree. A tour of
the emptied map is not a clear: nothing blocks the way and nothing draws the character back. It is one walk on one
layout, so the path error of every map stays unknown.

**`ClearTable`: do not fill it yet.**

- Counts: close, not settled. With a party for each group member the wall-layer rule reads m10 at 0%. Before the run the
  record said about 1150 or more would mean the old floor count; that reading used packs that were too small. The floor
  count for m10's cleared layout (layout 2) alone was 1672, 42% high, and is 1838 with the right packs. Still open: why
  m11 and m24 hold 12% to 14% fewer packs than the model.
- Paths: **not good enough**. One walk on one layout (above) gives no error estimate. The spanning tree stays an index
  that compares maps, not a walking distance. A second walked tour, on a map of another shape, would show whether the
  ratio of 1.45 holds.

Later clears:

- **m33** (Zhar's Sanctum): only its first level is placed monsters only (`NumMon` 0, one DS1 monster, plus the plugin's
  bosses). Its other three levels roll packs as usual, so it needs no clear of its own for the count.
- **m37** (Outer Void): random packs plus three placed superuniques; the plugin's random bosses are a few monsters in
  about 500, so they change the count little. Their experience is the value line's question, not this table's.
