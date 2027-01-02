# Map notes (BRODIABLO/Diablo#1538)

Danger colours, a boss damage line and two experience lines on white, magic, rare and unique maps, corrupted or not, under
the [Item Notes](item-notes.md) setting. The rules are `plugin/common/item_notes/map_*.h`; host checks
`plugin/tests/map_notes_check.cpp` (rules) and `plugin/tests/map_notes_wiring_check.cpp` (from stat entries to the
tooltip text, against the committed tables).

A map's kind is its `misc.txt` `type`: `t1m` to `t3m` (tier), `t4m` (dungeon), `t5m` (unique). Its level is `len`, its
area level `levels.txt` `MonLvlEx(H)`. The rolls are the item's stats, found in `itemstatcost.txt` by name. A map's own
item level is not used: the client reads 1.

## Danger limits

The limits are the numbers of the map warnings of
[Erazure-Main.filter](https://github.com/FiltersBy-Erazure/PD2-Loot-Filter/blob/dd84bfbde06d9bf552e36c55a8881de49f34183b/Erazure-Main.filter),
used with permission, matched by effect. A roll is the size of the stat; "player" rolls are penalties.

"All" is tier maps, dungeons and unique maps. "Treacherous" is a map with the `treacherous` stat (an ear).
The ranges are what pd2rX's `magicprefix.txt`, `magicsuffix.txt`, `uniqueitems.txt` and `cubemain.txt` can roll. Magic
maps use the magic-only affix rows too, with higher values. `itemtypes.txt` makes `t3m` a child of `t2m` and `t2m` of
`t1m`, so a higher tier also rolls the lower tiers' affixes.

| Roll | `itemstatcost.txt` stat | pd2rX range | Red | Purple | Conditions | In pd2rX |
| --- | --- | --- | --- | --- | --- | --- |
| Monster crushing blow | `map_mon_crushingblow` | affixes 15-45 (magic 23-68), ear +20, Warlord of Blood map 5-10 | 15 | 25 | all | every affix or ear roll is at least red; only the unique map's is never coloured |
| Monster deadly strike | `map_mon_deadlystrike` | corruption 4-8 / 8-12 / 12-16 by tier, dungeons 15-20, ear 10, unique maps 4-6 and 10-20 | 4 | 10 | all | always coloured; the filter's grey 1-3 cannot roll |
| Monster maximum life | `map_mon_maxhp_percent` | affixes 4-40 (life leech and curse resistance affixes set it too, up to 120), corruption 10-35, unique maps 15-40 | 15 | - | 15-24: uncorrupted tier maps; 25+: tier and unique maps; not treacherous; not dungeons | both show and not |
| Monster attack and cast speed | `map_mon_fasterattackrate`, `map_mon_fastercastrate` | magic affixes 60-150, ear 50, City of Ureh map 40-60 | 20 | - | all | every roll is red; rare maps cannot roll it |
| Monster physical damage | `map_mon_ed%` | magic affixes 15-38, ear 25 | 10-14 on uncorrupted tier maps; 15 everywhere | - | all | every roll is red; the 10-14 band never shows |
| Player attack and cast speed | `map_play_fasterattackrate`, `map_play_fastercastrate` | corruption 5-15 / 15-25 / 25-35 by tier | 1 | 20 | all; not treacherous | T1 never purple, T3 always purple |
| Player physical damage reduction | `map_play_damageresist` | corruption 5-10 / 10-15 / 15-20 by tier, ear 5 | 5 | 15 | all | always coloured; T1 never purple, T3 always purple |
| Player maximum resistances | `map_play_max*resist` | corruption 2-3 / 3-4 / 4-5 by tier, ear 5 | 3, all four penalised | - | all; not treacherous | only a T1 roll of 2 stays uncoloured |
| Extra elemental damage, 2 kinds | `map_mon_phys_as_extra_*` | rare affixes, one kind each; ears; unique maps | 2 kinds | - | tier maps and dungeons; not treacherous; corrupted: only two of lightning, cold, fire | - |
| Extra elemental damage, 3 and 4 kinds | same | same | 3 kinds (not treacherous) | 4 kinds | all | 4 needs an ear; 5 cannot roll |
| Added Stygian Dolls | `map_glob_add_mon_doll` | one prefix | - | any | tier and unique maps | always purple when rolled |
| Added Burning Souls | `map_glob_add_mon_souls` | one prefix | native | any | tier and unique maps; red on Ashen Plains and Sanatorium | - |
| Added Succubus Witches | `map_glob_add_mon_succ` | one prefix | native | any | tier and unique maps; red on Bastion Keep, Shadows of Westmarch, Demon Road, Zhar's Sanctum, Imperial Palace, Descent | - |
| Added Minions of Destruction | `map_glob_add_mon_shriek` | one prefix | native | any | tier and unique maps; red on Imperial Palace | - |
| Added Reanimated Horde | `map_glob_add_mon_horde` | one prefix | any | - | tier and unique maps | always red when rolled |
| Extra boss | `map_glob_extra_boss` | one rare prefix | any, on 12 maps (`ExtraBossRed`) | - | uncorrupted tier maps; not treacherous | never coloured on the other maps |
| Monster pierce | `map_mon_pierce` | affixes 30-135 | 30, on the maps whose monsters fire piercing missiles (`PiercingMonsters`) | - | not treacherous | every roll is red on those maps |

No other roll is coloured. The filter's grey and teal tags (ghosts, fetishes, vampires, cows, drop chances, skill damage,
monster velocity) are not danger colours. Its warnings for monsters a map has without rolling them would add a line, so
they are not copied; "native" above only turns a rolled purple into red.

### Limits that depend on the character (BRODIABLO/Diablo#1799)

`map_character.h` judges these rolls against the character hovering the map, so gear changes move them without a
restart. Where a fixed limit above also colours a line, the stronger colour wins. None on treacherous maps.

`core-ui` reads through PluginSDK: `UnitService::getLocalPlayer` and `getPlayerInfo` (class, level) and
`StatService::readStat` (maximum life 7, replenish life 74, hit recovery 99, resistances 39, 41, 43, their maximums
40, 42, 44, defense 31, dexterity 2, defense percents 171 and 16, defense override 182). The maximums are read as
`ValueKind::Native`, before `core-rules` holds them at 15 (the limit of 90): what a character has over 15 makes up for a
map that lowers the maximum (BRODIABLO/Diablo#2178). For Holy Shield it reads the
skill and level (350, 351) in the stat list of state 101 with `forEachStatList` and `readListStat`, and the skill's
`calc1` with `SkillService::evaluateSkillCalc`.

Inside a map, the character's stats already hold that map's rolls. `core-ui` reads the same stats in the list of state
`map` (244), which `core-events` puts on the player, with `StatService::readStateStat`, and takes them off before it
judges the hovered map: `WithoutMap`. So a map has the same colours in town and inside another map. The cap and the floor
of -100 apply after that. A map's maximum life percent would stay in; no map rolls it.

Measured beside the character screen in Hell (a level 99 amazon, 2026-12-28):

- The game's resistances do **not** carry Hell's penalty: with none from items they read 0 where the screen shows -100,
  and 9, 17, 0 where it shows -91, -83, -100. The plugin adds -100 (`difficultylevels.txt`), in every difficulty, as
  maps are played in Hell.
- Stat 31 is **not** the screen's defense: it lacks dexterity / 4. It read 6, 18 and 54 where the screen showed 12, 24
  and 61 (dexterity 25, 25, 28).

The defense is the game's own calculation, read in its code (`0x347b10`, D2RLoader 1.4.2), which the character screen
and a monster's to-hit roll share. The percents on top were measured beside the character screen too (Iron Skin, Shout,
Defiance with Holy Shield, and stats 16 and 182 set by cheat):

```
base    = stat 31 + dexterity / 4
percent = stat 171 (skills) + stat 16 (items, passives, the map's roll) + Holy Shield's calc1, with a shield held
defense = base + base x percent / 100, then + that x stat 182 / 100 (Berserk: -25)
```

pd2rX puts a map's defense roll on the player as stat 16 (`plugin/core-events/maps/native_stats.h`, stats 463 and 675), so
it adds to the character's own percents instead of cutting the finished defense: with +220% of their own, a -40% roll
takes 320% of the base to 280%.

| Roll | Value compared | Red | Purple |
| --- | --- | --- | --- |
| Life drain | seconds to die: life in 1/256 / (25 x -(replenish life + the roll)) | under 150 | under 90 |
| Lower resistances | the most fire, cold or lightning resistance lost, between the floor of -100 and the cap (75 + maximum, at most 95; the map lowers it too) | 5 on uncorrupted tier maps, 10 elsewhere | 15 |
| Lower defense | how many more monster hits land, in % | 15 | 50 |
| Monster attack rating (not on dungeons, which always roll a large one) | how many more monster hits land, in % | 15 | 50 |
| Slower hit recovery | recovery frames added, from the class's frame table (`animdata.d2`, mode GH) | 2 | 4 |

A map that takes the character's faster hit recovery total to -36 or lower is always purple: it is the worst case.
A druid in wolf or bear form is judged with the druid's own hit recovery table.

The chance to hit is PD2's, as `core-rules` rolls it (`Pd2Chance` in `plugin/core-rules/skill/common.h`), for a normal monster of the
map: its level is the area level plus the map's area level roll, its attack rating `monlvl.txt` `L-TH(H)` of that level plus a fifth. Lower block and monster defense are not built.

## Boss damage

Each element shows in the colour of the Immunities line ([item notes colours](item-notes.md#colours-brodiablodiablo1832)). `Boss damage: Fire / Cold`, in the order Physical, Fire, Cold, Lightning, Poison, Magic. The list is every boss the map
names (all of them on maps with several). The line lists Physical only when it is the only type: River of Blood shows
`Fire / Poison`, Kyovashad `Physical`. The table below records every type, Physical included. Read from:

- the boss rows: `plugin/core-events/maps/native_area.h` `Swaps` and `ImperialSwaps`; Demon Road's `DemonRoadBoss` is
  placed by its DS1;
- `monstats.txt`: `A1/A2/S1MinD(H)` (physical), `El1-3Type`, `Miss*`, `Skill1-8`, `spawn` (the Torajan and Kyovashad
  bosses only hatch or spawn their attackers);
- `skills.txt`: `MinDam` and `SrcDam` (physical), `EType` where the skill has `EMin`, its server missiles;
- `missiles.txt`: the same columns and sub-missiles.

A curse or buff with an element type and no damage is not counted, nor stun or mana burn. `SrcDam` and `SrcDamage`
are shares of the monster's base damage: they count as physical only where the monster has base physical damage.
`BastionBoss` and `lernaeanhydra2` have none, and no skill or missile with physical damage of its own.

| Map | Boss rows | Types |
| --- | --- | --- |
| m01 Fall of Caldeum | `act2hireTraitorBoss` | Physical, Magic |
| m02 Throne of Insanity | `ThroneBoss` | Physical, Fire, Cold |
| m03 Ancestral Trial | `IceBoss` | Physical, Cold |
| m04 Torajan Jungle | `torajanBoss` | Physical, Poison |
| m05 Canyon of Sescheron | `CanyonBoss` | Physical, Cold |
| m06 Phlegethon | `megademonboss` | Physical, Fire |
| m07 River of Blood | `baalminionboss`, `griswoldmap` | Physical, Fire, Poison |
| m08 Horazon's Memory | `ArcaneBoss` | Physical, Magic |
| m09 Arreat Battlefield | `SiegeBoss` | Physical, Fire, Magic |
| m10 Ashen Plains | `AshenBoss` | Physical, Fire, Lightning |
| m11 Kehjistan Marketplace | `MarketBoss` | Physical |
| m12 Blood Moon | `CowBoss` | Physical, Cold, Lightning |
| m13 Ruins of Viz'jun | `unravelerboss` | Physical, Poison |
| m14 Skovos Stronghold | none | no line |
| m15 Pandemonium Citadel | `archerBoss` | Physical, Fire, Lightning |
| m16 Shadows of Westmarch | `westmarchMapBoss` | Physical, Fire |
| m17 Sewers of Harrogath | `SewerBoss` | Physical, Lightning |
| m18 Bastion Keep | `BastionBoss` | Cold |
| m19 Kyovashad | `KyovoshadBoss` | Physical |
| m20 Sanatorium | `doomknight3LibraryBoss` | Physical, Magic |
| m21 Ruined Cistern | `lernaeanhydra2` | Fire |
| m22 Royal Crypts | `leoricMapBoss` | Physical, Magic |
| m23 Tomb of Zoltun Kulle | `TombBoss` | Physical, Fire, Poison |
| m24 Lost Temple | `spiderboss` | Physical, Poison |
| m25 Halls of Torture | `TortureHallsBoss` | Physical, Fire |
| m26 Poisoned Well | `PoisonedWellBoss` | Physical, Poison |
| m27 Demon Road | `DemonRoadBoss` | Physical |
| m28 Fortress of Aranoch | `DarkTempleBoss` | Physical, Lightning |
| m29 Descent from Mount Arreat | `DescentBoss` | Physical, Fire |
| m30 Plains of Torment | `fingermageboss` | Physical, Fire, Cold, Magic |
| m31 Sanctuary of Sin | `siegebeastMapBoss` | Physical, Fire, Cold, Lightning |
| m32 Steppes of Daken-Shar | `KanemithBoss` | Physical, Cold, Lightning |
| m33 Zhar's Sanctum | `ZharTheMad` and three minibosses | Physical, Fire, Lightning, Magic |
| m34 Warlord of Blood | `WarlordOfBlood`, two minibosses, `demonpillar` | Physical, Fire, Lightning, Poison |
| m35 Fallen Gardens | `Rakanoth`, `Iskatu` | Physical, Cold, Lightning, Poison, Magic |
| m36 Imperial Palace | `ImperialPalaceMiniBoss` and three `ImperialPalaceBoss*` | Physical, Fire, Cold, Lightning, Poison |
| m37 Outer Void | drawn at random from 27 bosses | no line |
| m38 City of Ureh | `UrehHydra`, `UrehRanger`, `CityofUrehMiniBoss`, `CityofUrehBoss` | Physical, Fire, Lightning |
| m39 Djinn's Domain | `DjinnLightBoss`, `DjinnDarkBoss` | Physical, Lightning, Poison, Magic |
| m40 Na-Krul's Abyss | `NaKrulBoss` | Physical, Fire |

Inferred, to confirm in game:

- Demon Road: the tables give its eruptions physical damage only, though they may look like fire.
- Torajan Jungle's poison comes from the eggs and maggots the boss hatches.
- Skovos Stronghold has no boss swap, but its DS1s place `SkovosBoss`. The Immunities line counts it; the Boss damage line
  does not list it yet (`none` above).
- Monsters that a boss summons by a skill are counted only where `monstats.txt` `spawn` names them or the skill carries
  damage (the Throne boss's hydra).

## Experience lines

`1.72x Experience` and `~1.2x at Level 98`. The second (BRODIABLO/Diablo#1798) rests on a model of each map, so it has one
decimal and a `~`.

### First line: against the same map without its rolls

On identified tier maps and dungeons that are not corrupted, with at least one roll of the table below. Not on unique maps.
No line when the value rounds to `1.00x`.

```
value = mix x fortify x ((1 - share) x (1 + density) + share x (1 + rarity)) x (1 + experience) x XP(area + bonus) / XP(area)
```

`share` is the part of a plain clear's experience that comes from champion and unique packs
([share of the packs](#share-of-the-packs)):

- **A map with clear data** (`MapClears`, the T1-T3 maps): its own share, computed from that data.
- **A dungeon, and any map without clear data:** 0.56.

| Term | Input | Error |
| --- | --- | --- |
| density | `map_glob_density`; the plugin scales the level's `MonDen(H)` by it | the engine may run out of spawn spots on high rolls, so the line can read high; not measured |
| rarity | `map_glob_monsterrarity`; it scales `MonUMin`/`MonUMax` | the same limit for packs |
| share | a T1-T3 map's champions, uniques and minions in `MapClears`, from the [monster model](map-clear-sizes.md#monster-model); else 0.56, the mean of five recorded clears | the model puts those five maps at 0.50 to 0.55 against their recorded 0.51 to 0.59 |
| experience | `map_play_addexperience` | exact |
| XP(level) | `monlvl.txt` `L-XP(H)`; area level from `levels.txt`, bonus from `map_glob_arealevel` | about 2.5% a level; rank offsets ignored |
| mix | added monsters: the level's `nmon` pool (`monstats.txt` `Exp(H)`, `Rarity`, mean group and party sizes, the minions' `Exp(H)`), then the same pool plus the added row with rarity 1 | the game picks 8 of the pool |
| fortify | `map_glob_skirmish_mode` v: the plugin scales density and packs by v% and awards kill experience twice; 2 x v% = 1 at 50 | bosses give it once, under 2% |

Not counted: an extra boss (under 2% of a clear). Monster life, damage and speed do not change experience.

Character level is not counted, so area level raises the value less than a level 98 character feels.

Worked examples (printed by the host check from the real tables):

- Fall of Caldeum, T1, share 0.57, density 33, rarity 35, experience 11: (0.43 x 1.33 + 0.57 x 1.35) x 1.11 =
  `1.49x Experience`.
- River of Blood, T3, share 0.54, density 100, rarity 55, experience 20, added Burning Souls:
  1.00 x (0.46 x 2 + 0.54 x 1.55) x 1.2 = `2.11x Experience`.

### Second line: against an average plain map, for the hovering character

On identified T1-T3 maps, corrupted ones included, for characters of level 80 to 98, except the hidden ones
([which maps show it](#which-maps-show-it)). It shows at `~1.0x` too: that is an average map.

```
monsters = normal x penalty(level) x (1 + density) + (3 x champions x penalty(level + 2)
           + 5 x (uniques + their minions) x penalty(level + 3)) x (1 + rarity)
per tile = monsters x mean Exp(H) x XP(level) x mix x fortify x (100 + own + map) / 100 / path tiles
value    = per tile of this map / mean per tile of the plain T1-T3 maps
```

- `level` is the area level plus the map's bonus; mix and fortify are those of the first line.
- `mean Exp(H)` is per monster of the `nmon` pool. Each member of a group brings its own minions
  ([groups and parties](map-clear-sizes.md#groups-and-parties)): a `fallen1` or `scarab1` type is one leader, and a type
  with two minion kinds takes their mean experience.
- `penalty(monster level)`: from character level 25, character/monster level below the monster; 81, 62, 43, 24% at 6 to 9
  levels above it and 5% from 10 on; then `experience.txt` `ExpRatio` / 1024. These are D2's rules; D2R's own function
  applies them.
- `own` is the character's `item_addexperience` from everything but a map. It changes the value only on a map that rolls
  experience: otherwise it multiplies this map and the average alike.
- The level and `own` are read for the character hovering the map: `UnitService::getPlayerInfo` and
  `StatService::readStat` of stat 85, less what the current map gives (`readStateStat`, state `map`).

**The tables do not hold the monsters of each kind and the length of the clear path.** The code takes them as data
(`MapClears` in `map_clears.h`, from [map clear sizes](map-clear-sizes.md)) for all 29 T1-T3 maps, which the average
needs, whether or not a map shows the line. The filter's figures are PD2's maps' and are not used.

#### Champions, uniques and their minions

| Monster | Experience against a normal one of its class | Level |
| --- | --- | --- |
| champion | x3 | area + 2 |
| unique (random or super) | x5 | area + 3 |
| minion of a unique | x5 | area + 3 |

Two sources, which agree:

- **The code**, read in the captured game image of D2RLoader 1.4.2 (`image.bin`, SHA-256 `0f927de2...90bf376`; addresses
  are RVAs). The boss modifier 4 (`0x495390`) tests the champion flag (4) at `0x495476`: a champion gets level + 2
  (`0x495494`) and experience x 3 (`0x4954a0`), anything else level + 3 (`0x4954b0`) and x 5 (`0x4954bc`). `0x49e780` runs
  the modifiers 1 to 4 (list at `0x1d1df80`) on the boss, then on each of its minions; the makers of random uniques,
  champions and superuniques all call it. A scan of the monster code
  (`0x493cc0` to `0x4a6000`) found no other place that sets the experience of a made monster.
- **Five recorded plain clears** at character level 90, where the bot logged each monster's class and flags. The
  experience gained divided by the sum of the formula's kills is 1.100 on m11, m20 and m24, 1.101 on m09 and 1.122 on m10;
  without the two multipliers it is 1.83 to 2.07. The character wore an Annihilus, which gives 5% to 10%.

Assumed: the champions, uniques and minions of each map come from the [monster model](map-clear-sizes.md#monster-model),
and boss monsters are of the map's mean class (in the clears their class gave 1.01 to 1.18 times the normal mean). If all
of their experience were 20% lower or 25% higher, no value would move by more than 3% at level 90 or 5% at level 98. At
20% lower, m14 would read 20% from the loot filter, at the limit; no other map would change sides.

##### Share of the packs

The first line's `share`. The 0.56 of a map without clear data is champions, uniques and their minions' part of the experience the formula gives the kills of
each of the five clears, without a level penalty, as in the first line:

| Clear | m09 | m10 | m11 | m24 | m20 | Mean |
| --- | --- | --- | --- | --- | --- | --- |
| Share of the packs | 0.51 | 0.53 | 0.57 | 0.58 | 0.59 | 0.56 |

Error of the 0.56: the standard deviation of the five is 0.04, the standard error of their mean 0.02, and with the
level penalty of a level 90 character no share moves by more than 0.006. It stands only for dungeons and maps without
clear data, where nothing measures it.

A map with clear data uses its own share, by the [monster model](map-clear-sizes.md#monster-model):
`PackShareOf` in `map_value.h` computes it from `MapClears`, so a changed count changes the share. With today's counts the
T1-T3 maps go from 0.37 (m12) to 0.58 (m15), mean .502, and the model puts the five recorded maps at 0.50 to 0.55. One
0.56 for every map was further off on a map unlike those five: with the second example's rolls, a share of 0.37 reads
2.20 where 0.56 reads 2.10 (+5%). That +5% is these rolls' alone: one roll of 50 by itself is 8% off on m12.

#### Which maps show it

Every T1-T3 map whose plain value at character level 90 is within 20% of the value in Erazure's loot filter
([Erazure-Main.filter](https://github.com/FiltersBy-Erazure/PD2-Loot-Filter), read 2026-12-29, numbers used with
permission), and also m25, by its test clear. By the comments in that file its numbers come from the author's own
offline model of a full clear of PD2's maps, so it is a second opinion, not a measurement. Our numbers are not fitted to
it: they decide only what is shown.

- **Hidden:** m14 (+21%) and m26 (+31%), `NoLevelLineMaps` in `map_clears.h`. m14 has no full test clear; it was within
  the limit before BRODIABLO/Diablo#2087. m26's full test clear did not bear our value out
  ([test clears](map-clear-sizes.md)).
- **Shown:** the other 27. m25 is -19% from the filter, and its full test clear gave 1.07 at level 90 against our 0.99
  and the filter's 1.22 (Vincent, 2026-12-30). m08, m09, m17 and m25 are 15% to 19% apart, near the limit.
- **Within 20% at level 90 but not at 98:** m25 (-27%). It shows the line at every level.
- **Later:** m30 to m40.

Mean difference 8% at level 90 and 10% at 98. Plain maps, no own bonus experience:

| Map | Ours, 90 | Filter, 90 | Difference | Ours, 98 | Filter, 98 | Difference |
| --- | --- | --- | --- | --- | --- | --- |
| m01 | 1.31 | 1.31 | 0% | 0.95 | 0.94 | +2% |
| m02 | 1.12 | 1.19 | -6% | 0.99 | 1.09 | -9% |
| m03 | 0.96 | 1.08 | -11% | 0.62 | 0.69 | -10% |
| m04 | 0.81 | 0.79 | +3% | 0.52 | 0.51 | +2% |
| m05 | 0.85 | 0.94 | -9% | 0.71 | 0.84 | -16% |
| m06 | 0.89 | 0.92 | -4% | 0.51 | 0.54 | -6% |
| m07 | 1.01 | 0.93 | +8% | 1.54 | 1.36 | +13% |
| m08 | 1.00 | 0.87 | +15% | 0.88 | 0.74 | +19% |
| m09 | 0.88 | 1.03 | -15% | 1.31 | 1.51 | -14% |
| m10 | 1.08 | 1.09 | -1% | 1.00 | 1.01 | -1% |
| m11 | 0.90 | 0.95 | -6% | 1.35 | 1.39 | -3% |
| m12 | 0.84 | 0.77 | +9% | 1.06 | 0.93 | +14% |
| m13 | 0.97 | 1.02 | -5% | 0.59 | 0.61 | -3% |
| m14 | 1.15 | 0.95 | +21% | 1.74 | 1.40 | +24% |
| m15 | 1.22 | 1.24 | -2% | 1.28 | 1.33 | -4% |
| m16 | 0.88 | 0.90 | -3% | 0.60 | 0.63 | -5% |
| m17 | 0.91 | 1.07 | -15% | 0.90 | 1.06 | -15% |
| m18 | 1.04 | 0.96 | +8% | 1.51 | 1.39 | +9% |
| m19 | 1.00 | 1.14 | -12% | 1.50 | 1.70 | -12% |
| m20 | 0.80 | 0.82 | -2% | 0.56 | 0.59 | -6% |
| m21 | 1.03 | 1.00 | +3% | 1.07 | 1.03 | +4% |
| m22 | 0.87 | 0.91 | -5% | 1.32 | 1.35 | -2% |
| m23 | 0.98 | 0.96 | +2% | 0.62 | 0.61 | +1% |
| m24 | 1.12 | 1.11 | +1% | 0.78 | 0.74 | +6% |
| m25 | 0.99 | 1.22 | -19% | 0.85 | 1.16 | -27% |
| m26 | 0.97 | 0.74 | +31% | 0.63 | 0.46 | +38% |
| m27 | 0.99 | 0.91 | +8% | 1.50 | 1.33 | +13% |
| m28 | 1.27 | 1.38 | -8% | 0.99 | 1.22 | -19% |
| m29 | 1.18 | 1.13 | +4% | 1.11 | 1.07 | +4% |

## In the game

`plugin/core-ui/item_notes/item_notes.cpp` reads `misc.txt`, `levels.txt`, `monstats.txt`, `monlvl.txt`,
`experience.txt` and `itemstatcost.txt` once at load; without them it logs why and the other item notes stay. A map's
rolls are its stat entries (`stats_read.h`).

- The boss, Experience and level lines are added with the other notes (`ItemTooltipListener`).
- The colours are an edit of the complete item text (`ItemTooltipEditListener`, part `Body`), no hook or patch.
- Both follow Item Notes: nothing when Off; with Hold key, a map with a line or a colour shows the hint until Ctrl.
- An unidentified map gets the boss line only.

### How a line is found

The SDK's `Stat` edit event names the stat of a single line, but grouped lines (all maximum resistances, attack and cast
speed, pierce) are only in the `Body` text. So every line is found in `Body`, by the strings `itemstatcost.txt` names for
the stat: `descstrpos` or `descstrneg` (by the sign of the roll) with `descstr2`, or the `dgrp` strings, read with the
SDK's `getStringByKey` in the game's language. A line that holds both strings, colour codes aside, is that roll's line.

- A coloured line loses its own colour codes (the corruption's red included) and ends on the code that was active after it
  before, so every other line stays byte-identical.
- A roll whose line is not found stays uncoloured and is counted. A language whose string is not written into the line as
  it is (a format inside it) would be such a case; only the English strings are checked.
- One stat can colour several lines only through its own kinds: each kind of extra damage is its own stat and line.

`core-ui` in the console prints, with the item notes counters, the number of map texts recoloured and for the last one its
code, the red and purple lines and the rolls with no line. A second line has the character the last hovered map was judged
against and what the current map gives and was left out; together they are the character screen's values. Nothing is logged per hover
([hot-path log lines](core-rules/hot-path-log-lines.md)).

## Game check

Not run yet. One setup: one slot, `cheat savecheatitems 1` first, `cheat level 90`, players 1. Proof: one screenshot per
case beside the `core-ui` counter line.

### A map with chosen rolls

Not verified in game; from the console guide of the `d2rloader-console` skill.

- `cheat spawn <code>,typ=m,inv=0` or `typ=r`, then `cheat idall`: a magic or rare map with random rolls (`typ=m` on m01
  and m30 was used by the #1708 check). `typ=n` is white, `typ=u` unique (m34).
- Chosen rolls: `cheat spawn <code>,typ=r,pre=<row>,suf=<row>,inv=0`. `cheat findaffixes <name>` gives the local row of
  an affix. Read `help cheat spawn` first; whether `pre=` and `suf=` can repeat on one item is not verified.
- Corrupted: apply a Worldstone Shard (`wss`) to the map, as a player does, until it rolls the line wanted.
  `cheat testmagicprefixes <row>` spawns one magic item per prefix row, but its base is not a map.

No console command that kills a whole map is known. `cheat killmonster` kills one nearby monster, and pd2rX's
`core-events kill <class>` or `kill unit <id>` kills one monster through the normal death path. Whether either awards
experience is not verified.

Do not use `cheat skillTestCleanup`: beside a living town character it can crash the game at `D2R.exe+0x2EFDE0`
([BRODIABLO/Diablo#1906](https://github.com/BRODIABLO/Diablo/issues/1906)). It takes living monsters out of their room
without a death, and their AI can still run. Use these instead:

- Monsters: `core-events kill`, one at a time. The monster dies normally and is not taken out of its room.
- Items on the ground: `clearitems`, without `cheat` in front (`cheat clearitems` does nothing). It removes only items.
- Missiles: no command clears only these. Let them end.
- Everything at once: Recreate Game in the Esc menu. It builds a new game, so set the check up again.

| Criterion | Action | Proof |
| --- | --- | --- |
| Red and purple rolls | Ctrl+hover one rare map that has a red and a purple roll, one of them on a grouped line if it can | colours match the table; the counter shows 0 rolls with no line |
| No other line changes | hover the same map with Item Notes off | immunity, tier and corruption lines are identical |
| Boss line | Ctrl+hover a Throne of Insanity and a Skovos Stronghold | the line on the first, none on the second |
| Experience line | Ctrl+hover a white map, a rare map and a unique map | only the uncorrupted rare map has it, at the value of the formula |
| Level line | Ctrl+hover white m28, m20, m07, m25 and m26 maps at character level 90 and 98 | m28 `~1.3x` then `~1.0x`, m20 `~0.8x` then `~0.6x`, m07 `~1.0x` then `~1.5x`, m25 `~1.0x` then `~0.9x`, none on m26 |

The limits on both sides and all 40 boss lines are the host checks' job, not the game's.

### Measuring a real clear

1. Use one map layout with an open path (Fall of Caldeum): a white map and a rolled one predicted at 2x or more, with no
   area level bonus, so the level penalty and the character's own experience cancel.
2. Clear each fully. Record experience (stat 13) before and after, and the kill count.
3. Do two clears of each. If a pair differs by more than 10%, do a third.
4. Compare rolled / white with the line. The kill counts give the density error, experience per kill the pack share.

Measured (run `20261226-1538-map-clears`, `scripts/clear.py`): 1.70x against 1.68x shown, 1.84x against 1.90x.
