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
| m01 | Fall of Caldeum | 1 | 3 | 1025 | 983-1069 | 703 | 651-735 | 1-3 |
| m02 | Throne Map | 1 | 3 | 1250 | 1130-1327 | 817 | 753-865 | 1 |
| m03 | Ice Map | 1 | 3 | 1402 | 1217-1509 | 952 | 810-1046 | 1 |
| m04 | Jungle Map | 1 | 3 | 1748 | 1581-1989 | 1240 | 1081-1403 | 1 |
| m05 | Canyon Map | 1 | 3 | 1327 | 1270-1400 | 962 | 927-1031 | 1 |
| m06 | Lava | 1 | 3 | 1977 | 1639-2417 | 1133 | 962-1332 | 1 |
| m07 | River Of Blood | 1 | 4 | 1175 | 1153-1194 | 952 | 927-982 | 1 |
| m08 | ArcaneMap | 1 | 2 | 1687 | 1687-1687 | 1036 | 1036-1036 | 1 |
| m09 | Siege Map | 1 | 2 | 1334 | 1321-1348 | 1165 | 1155-1175 | 1 |
| m10 | Ashen Plains | 1 | 3 | 1508 | 1335-1672 | 901 | 811-978 | 1 |
| m11 | Desert Map | 1 | 1 | 1261 | 1261-1261 | 1052 | 1052-1052 | 1 |
| m12 | Graveyard Map | 1 | 3 | 1750 | 1619-1849 | 1027 | 966-1077 | 1 |
| m13 | Kurast | 1 | 3 | 1754 | 1746-1764 | 1062 | 1059-1066 | 1 |
| m14 | Skovos Stronghold | 1 | 2 | 1483 | 1482-1485 | 900 | 899-901 | 1 |
| m15 | Pandemonium Citadel | 1 | 3 | 867 | 837-895 | 755 | 721-776 | 1 |
| m16 | WestmarchMap | 1 | 3 | 1164 | 1065-1214 | 904 | 816-949 | 1 |
| m17 | Sewers | 1 | 3 | 1345 | 1271-1420 | 887 | 844-930 | 1 |
| m18 | Fortress Map | 1 | 3 | 1621 | 1548-1694 | 789 | 742-815 | 1 |
| m19 | KyovashadMap | 1 | 2 | 1110 | 1102-1117 | 972 | 960-984 | 1 |
| m20 | LibraryMap | 1 | 3 | 1249 | 1235-1258 | 1180 | 1165-1198 | 1 |
| m21 | Ruined Cistern | 1 | 3 | 1108 | 1078-1134 | 808 | 784-826 | 1 |
| m22 | CryptsMap | 1 | 3 | 1185 | 1099-1273 | 1009 | 926-1084 | 3-4 |
| m23 | Tomb Map | 1 | 4 | 1651 | 1612-1725 | 798 | 761-878 | 1 |
| m24 | Lost Temple | 1 | 3 | 848 | 817-864 | 837 | 806-876 | 1 |
| m25 | HallsOfTortureMap | 1 | 3 | 1583 | 1564-1607 | 1251 | 1228-1268 | 1 |
| m26 | PoisonedWellMap | 1 | 3 | 1270 | 1260-1283 | 851 | 844-857 | 1 |
| m27 | Demon Road | 1 | 4 | 1492 | 1485-1499 | 925 | 921-931 | 1 |
| m28 | DarkTempleMap | 1 | 3 | 1795 | 1745-1829 | 1088 | 1075-1095 | 1 |
| m29 | DescentMap | 1 | 4 | 1329 | 1297-1351 | 885 | 852-910 | 1 |
| m30 | Torment Map | 2 | 3 | 2481 | 2431-2578 | 1463 | 1417-1542 | 2 |
| m31 | SanctuaryOfSinMap | 2 | 3 | 1564 | 1509-1602 | 1220 | 1181-1246 | 2 |
| m32 | KanemithOutside | 2 | 1 | 2035 | 2035-2035 | 1169 | 1169-1169 | 5 |
| m33 | ZharLibraryMap | 4 | 1 | 1462 | 1462-1462 | 1449 | 1449-1449 | 6 |
| m34 | HellcavesMap | 2 | 1 | 1975 | 1975-1975 | 1719 | 1719-1719 | 3 |
| m35 | FallenGardensMap | 2 | 1 | 1412 | 1412-1412 | 1186 | 1186-1186 | 4 |
| m36 | ImperialPalaceMap | 2 | 1 | 1554 | 1554-1554 | 1278 | 1278-1278 | 2 |
| m37 | OuterVoidMap | 1 | 1 | 533 | 533-533 | 812 | 812-812 | 3 |
| m38 | UrehCityMap | 2 | 1 | 1229 | 1229-1229 | 1296 | 1296-1296 | 2 |
| m39 | DjinnsDomainMap | 3 | 1 | 1506 | 1506-1506 | 1456 | 1456-1456 | 15 |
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
Each makes one roll per 3 x 3 sub-tiles: of the whole room (`Logicals` 0: 173 rolls in a full room), or, for `Logicals`
1, of its drawn floor, taken as 25/9 rolls per floor cell. A roll spawns a pack with `MonDen(H) + 1` chances in 100,000,
if 20 random tries find a free point. A pack is the `Rarity`-weighted mean group and party of the `nmon` pool. `MonUMin`
packs, plus 6% of the rest up to `MonUMax`, are unique (1 + 3 to 6) or champion (2 to 4) packs; the champion share of
20% is assumed. DS1 monsters are added. Not counted: monsters summoned or revived, events, and bosses the plugin adds
without a DS1 object (a boss swapped for a placeholder keeps the placeholder's count).

### `Logicals` 1 is an approximation

In D2MOO (`DrlgDrlgLogic.cpp`) a spawn region is cut by walls only: the fill stops at wall tiles of wall layer 1 (roofs
and object walls excepted), and the empty cells inside a region are rolled too. The script counts drawn floor cells
instead. A one-off recompute with wall-cut regions, not part of the script, gives these monsters on layout 0 of the entry
level. It was read both ways, as the DS1's first and as its second wall layer, because which one D2MOO's layer 1 is has
not been established. "Model" is the
same recompute without the cuts; on m01 it is within one monster of the script.

| Map | Model | First wall layer cuts | Second wall layer cuts |
| --- | --- | --- | --- |
| m01 | 982 | 936 | 965 |
| m10 | 1334 | 1075 | 1301 |
| m14 | 1482 | 1156 | 1512 |
| m27 | 1487 | 1115 | 1335 |
| m24 | 856 | 1030 | 1527 |
| m20 | 1255 | 1156 | 1693 |
| m19 | 1116 | 1200 | 1507 |
| m34 | 921 | 1300 | 1331 |

m01, the only measured map, reads nearly the same all three ways. So it says nothing about maps with sparse floor, where
the readings part (m24, m34).

## Path model

One walkable point is taken in each walkable room, and the path is the minimum spanning tree that joins them by walking
distance over the sub-tile grid (4 directions), in tiles of 5 sub-tiles. It needs no entry point. A real clear walks back
and forth, clears a screen around the character and may teleport, so the number compares maps with each other; it is not
a distance a player walks. Links between separate areas (portals) are not counted.

## Expected error

**These numbers are not to be used for the tooltip before the m11 and m24 clears below.**

Only one map was ever measured: four full clears of Fall of Caldeum (m01), run `20261226-1538-map-clears`. All four ran
on layout 0 (`caldeum.ds1`): 88 of the 92 rooms the game counted fit it, against 52 and 60 for the other two layouts.
Brought back to density 0 they are 781, 882, 822 and 790 kills (mean 819; the two white clears differ by 13%).

| | m01, layout 0 |
| --- | --- |
| Model | 983 |
| Measured | 819 (781 to 882) |
| Difference | +20% (+11% to +26% against a single clear) |

The model has 95 walkable rooms on that layout, close to the 92 the game counted; the excess is in the packs (about 308
against about 240 estimated from the flags). A possible cause, not verified, is that the game rolls over rectangles of
floor and loses the remainder of each, but that explains only about a third of the excess (922 instead of 983). No factor
is applied to hide it.

The other 39 maps have no measurement. An error shared by all maps cancels in the value line; an error of one group does
not. These figures are judgement, not measurement. For `Logicals` 1 maps they follow the largest gap between the model
and either wall-cut reading (the mean of the entry level's layouts):

| Maps | Expected error against other maps | Why |
| --- | --- | --- |
| m01 m04 m06 m09 m18 m21 | 25% | both readings within 11% of the model |
| m10 m13 m14 m16 m17 m26 m27 | 35% | a reading is 14% to 26% away: lower on m10, m13, m14, m17 and m27, higher on m16 and m26 |
| m19 m20 m22 m31 m34 | 50% | a reading is 34% to 45% higher |
| m24 | 80% | the second reading is 76% higher |
| m35 m36 | 50% | the first reading is 36% to 43% lower |
| `Logicals` 0: m02 m03 m05 m07 m08 m11 m12 m15 m23 m25 m28 m29 m30 m32 m39 m40 | 40% | the whole-room roll was never measured; if m01's excess comes from the floor rectangles, these read low beside it |
| m33 m38 | 40% | several levels |
| m37 | 40% | its bosses come from the plugin's random sets |

Maps of several levels (m30 to m36, m38, m39) also carry portals, boss rooms and plugin spawns.

Path lengths were never measured at all: their error is unknown.

**Smallest measurements in game**, about 4 minutes each, one plain full clear:

- m11 (Desert Map: one layout, `Logicals` 0; the model says 1261 kills). Near 1050, m01's excess is shared and the ratios
  stand; near 1261, `Logicals` 1 maps need the correction. It cannot tell the wall-cut readings apart.
- m24 (Lost Temple, `Logicals` 1): it tells the readings apart. By layout 0 / 1 / 2 the model says 856 / 811 / 858, the
  first reading 1030 / 935 / 909 and the second 1527 / 1414 / 1496, so note which layout the clear ran on. The first
  reading is only 6% to 20% above the model, near the spread of two clears.

A clear of m37 would then settle that map.

- **m33** (Zhar's Sanctum): only its first level is placed monsters only (`NumMon` 0, one DS1 monster, plus the plugin's
  bosses). Its other three levels roll packs as usual, so it needs no clear of its own for the count.
- **m37** (Outer Void): random packs plus three placed superuniques; the plugin's random bosses are a few monsters in
  about 500, so they change the count little. Their experience is the value line's question, not this table's.
