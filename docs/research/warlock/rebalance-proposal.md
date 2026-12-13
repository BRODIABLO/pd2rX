# Warlock rebalance proposal

Status: **historical design proposal.** The [Warlock feature log](../../features/warlock.md#changes-from-d2rs-warlock)
records the accepted implementation and [omitted proposals](../../features/warlock.md#proposals-omitted-from-the-promotion).
The owner accepted all three trees on 2026-12-10 after qualitative playtesting. The timed benchmarks in section 9.4
were not run. Epic
[#2983](https://github.com/synpoox/pd2-resurrected/issues/2983), extending [#1644](https://github.com/synpoox/pd2-resurrected/issues/1644);
goals and earlier targets are in [docs/features/warlock.md](../../features/warlock.md) (#149, #195).
Written 2026-12-06 against `next` at `5933d22b`.

**How to read the evidence tags**

| Tag | Meaning |
|---|---|
| **[C]** | Confirmed: read from a committed table or code, cited as `file:row/column`. Tables are in `files/data/global/excel/`. |
| **[E]** | Estimate: computed from confirmed table values with a stated assumption (tooltip-level damage, cast rate). |
| **[W]** | Secondary web source (guide, fan patch notes). Not checked in game. |
| **[H]** | Hypothesis. The table cannot answer it; a game check is listed in section 9. |

No game was launched for this plan. Every damage figure is tooltip-level arithmetic from the tables, not a measurement.
The port has no damage meter (`plugin/core-rules/skill/combat_statistics.cpp` counts kills and deaths only).

**Baseline facts**

- The 30 Warlock rows (`skills.txt`, `charclass=war`, ids 373-402) and their helper rows are cell-for-cell D2R build 93847,
  and 93847 equals 95032 (D2R 3.4) for the whole of `skills.txt`, `skilldesc.txt`, `missiles.txt`, `states.txt`,
  `monstats.txt`, `pettype.txt` and `charstats.txt` **[C]** (diff of toolkit `d2r-data/93847` against `95032` and the
  committed tables: 0 cells). Blizzard's 3.3 and 3.4 Warlock fixes were code-only, so no re-baseline is due.
- The committed rows already carry Blizzard's one real rebalance (3.2, May 2026): Demonic Mastery 2/3 demons at 5/10
  points, Echoing Strike 90% weapon damage, Eldritch Blast flat 5% steal, Bind Demon 20-56% chance **[C]** values,
  **[W]** patch notes.
- Formula legend (`skillcalc.txt`) **[C]**: `ln12 = par1+(lvl-1)*par2`; `dm12 = 110*lvl*(par2-par1)/(100*(lvl+6))+par1`;
  `ln91` uses Param9/10, `ln21` Param11/12, `ln43` Param13/14. `blvl` = hard points (usable bare in a calc, as in `skills.txt:Fire Ball/aurarangecalc`), `lvl` includes +skills.
  Level columns in this document are **1 / 10 / 20 / 30 / 40**; 30 and 40 mean 20 hard points plus gear.

---

## 0. Summary

The Warlock is not uniformly overpowered. Per hit, most of its numbers sit at or below PD2's. It breaks PD2's rules in
*shape*: power that costs one point, debuffs that sit outside the curse system, a free teleport, a vanilla-sized
percent-life explosion, and pet scaling that is weak at 20 and far too steep at 40. The proposal fixes shape first and
leaves raw damage for the measured tuning pass that `warlock.md` already requires.

| # | Problem | Severity | Fix in one line |
|---|---|---|---|
| 1 | Sigil Death: flat 13% execute plus a 70-120%-of-life explosion on every kill (PD2 Corpse Explosion is 5-10%) | Critical | Explosion to 5-10%, execute scales with hard points |
| 2 | One-point defensive stack: Blood Oath 25% redirect, Hex Siphon -33% enemy damage, Sigil Lethargy -50% speed, Psychic Ward with no cooldown, Consume +24-44% life | Critical | Key each to hard points, cap it, give Ward PD2's 2 s cooldown |
| 3 | Blade Warp: a teleport with a flat 0.8 s cooldown from one point, outside PD2's teleport rule | High | Dragon Flight's cooldown curve; no-teleport areas are checked and reported, no engine rule (D4) |
| 4 | Tainted Fire Ball: 20%/level synergy times an uncapped soft mastery. 1.8-2.2k at 20 but 15-17k splash at 40, on about 35 hard points | High | Flatten the curve, PD2-sized synergies from two summons |
| 5 | Bind Demon: permanent, affix gates open to +skills; targets limited to D2R's monpet.txt rows (no PD2-only monsters, no Lucion spawns) | High (unknown) | Hard-point the affix gates; gates, chance and health cap are monpet data, keep D2R stock values (owner, 2026-12-06) |
| 6 | Hexes and sigils ignore PD2's curse rules (slot, curse resistance map affix) | High | Owner decision D3: they stay outside the curse system; values are level-scaled and capped instead |
| 7 | Goatman is a dead endgame pet (2.1-2.6k per hit at 40 against Dire Wolf 5.8-6.6k) | Medium | Raise its own scaling and add summon synergies |
| 8 | Synergies are off PD2's pattern: 35-50%/level on flat magic, cross-tree sources, two dead formulas | Medium | 2-3 in-tree sources at 8-20%/level, endpoint-neutral |
| 9 | Echoing Strike, Mirrored Blades, Miasma clouds: real output unknown (engine black boxes) | Medium (unknown) | Measure first; levers are pre-agreed in section 3 |
| 10 | Data defects: Flame Wave burn now reads PD2's `meteorfire`, grimoires can roll -5% move speed, Cleave arc shrinks at level 20, two unclosed formulas, two wrong tooltips | Low, certain | Fix in the first work package |

Ring of Fire is **not** on the list. It was flagged as "Combustion without the cooldown", but under the port's next-hit
rule it lands one hit per target per cast, and at that rate it does 0.5-0.9x PD2's own cooldown-free Nova (section 7.2).

**The owner's decisions** are recorded in section 10.

---

## 1. Current balance assessment

### 1.1 Root causes

1. **Soft points buy what PD2 sells for hard points.** Almost every Warlock value reads `lvl`. PD2 keys counts, caps and
   cross-skill bonuses to `blvl` (Golem Mastery `1+blvl/5`, Revive `3+blvl/4`, skeletal mages `blvl`) **[C]**
   `skills.txt:Golem Mastery, Revive, Raise Skeletal Mage`. With one hard point and +20 from gear a Warlock gets Blood
   Oath's full 25% redirect, Engorge's 55% pet life steal, Consume's +25% life for 7 minutes and all four Bind Demon
   affix tiers **[C]** `skills.txt:Blood Oath/calc1, Engorge/aurastatcalc2, Consume/aurastatcalc1, Bind Demon/calc2-5`.
2. **Flat values that never scale.** Hex Siphon -33% enemy damage, Sigil Lethargy -50% attack and move speed, Sigil
   Death 13% execute and its explosion, Hex Bane -25% enemy attack rating, Eldritch Blast 5% steal are constants **[C]**
   `skills.txt:Hex Siphon/aurastatcalc1, Sigil Lethargy/Param7-8, Sigil Death/Param1-2, Hex Bane/aurastatcalc2`.
3. **A second debuff system beside curses.** No Warlock state has `curse=1` **[C]** `states.txt:hexbanedebuff,
   hexsiphondebuff, hexpurgedebuff, sigillethargy, sigilrancor, sigildeath, death_mark, apocalypse`. PD2's curse rules
   (one curse slot, curse resistance, the map affix that adds curse resistance) read only that flag **[C]**
   `plugin/core-rules/item/curses.cpp`. So a hexed, sigil-slowed, Apocalypse-debuffed monster can also carry a curse.
4. **Vanilla numbers PD2 already rejected.** Sigil Death Explosion is 70-120% of the victim's life, the vanilla Corpse
   Explosion value. PD2's is 5-10% **[C]** `skills.txt:Sigil Death Explosion/Param1-2, Corpse Explosion/Param1-2`.
5. **PD2 rules that are keyed by skill id skip the Warlock.** The teleport rule covers Teleport, Blink, LucionBlink and
   MonBloodwarp only **[C]** `plugin/core-rules/skill/teleport.cpp`. PD2's slow block on prime evils covers `item_slow`
   and Slow Missiles only **[C]** `plugin/core-rules/skill/slow_prime_evil.cpp`.
6. **Engine black boxes.** D2R's Warlock functions (srvdofunc 154-167, aura event functions 33-40) are undocumented
   beyond slot numbers **[C]** toolkit `knowledge/d2r-93847-addresses.md`. What Echoing Strike, Bind Demon, Blood Oath,
   Psychic Ward and the sigils really do cannot be read from a table.

### 1.2 Problems ranked

**Critical**

- **C1. Sigil Death.** Slays ordinary targets under `calc1` (13% life at every level) and champions, uniques and superuniques under `calc2`
  (a fixed 10%); the filter excludes monsters flagged `boss` or `primeevil` (some PD2 map bosses lack the `boss` flag and stay eligible), and every kill inside the sigil explodes for
  70-120% of that monster's life, half as fire, with no corpse, mana or cooldown **[C]** `skills.txt:Sigil Death,
  Sigil Death Explosion`; that it chains through a pack is **[H]**. Every fire build takes it (Apocalypse requires it).
  PD2 also raised the Hell Static Field floor to 85% (D2R 50%) **[C]** `difficultylevels.txt:Hell/StaticFieldMin`:
  PD2 keeps percent-life damage small.
- **C2. Defensive layering from token investment.** About 12 hard points buy: 25% of damage taken moved to demons (split evenly across up to 3, unresisted),
  -33% enemy damage, -50% enemy attack speed, an ~800-point absorb with no cooldown that stuns each melee attacker for
  3 s, and +25% life. The class also has the Paladin's life growth (2 per level, 3 per Vitality) **[C]**
  `charstats.txt:Warlock/LifePerLevel, LifePerVitality`. Against melee the three multiplicative layers alone cut intake
  to about 25% (0.75 x 0.67 x 0.5) **[E]**; that the layers multiply is **[H]**.

**High**

- **H1. Blade Warp.** `warp=1`, `localdelay=20` (0.8 s), 15 mana flat, same at every level, plus about 1.1k magic damage
  on landing, scaled by Mirrored Blades' `calc6` (half at Mirrored Blades 0, 109% at 20) **[C]** `skills.txt:Blade Warp`. Every other PD2 warp pays: Dragon Flight `max(51-lvl,25)` frames, Blood
  Warp `max(150-5*lvl,0)` frames plus 12% life, Enigma grants charged Blink, Teleport carries a 1 s mastery debuff
  **[C]** `skills.txt:Dragon Flight, Blood Warp`, `runes.txt:Enigma`, `teleport.cpp`. Whether Blade Warp obeys
  `levels.txt` Teleport and `disable_tele` is **[H]**.
- **H2. Summon Tainted's curve.** Fire Ball base 123-148 at 20 and 603-668 at 40, times Blood Boil's 20% per hard point
  (x5), times Demonic Mastery's +10% fire mastery per soft level (x3 at 20, x5 at 40): 1,845-2,220 at 20 and
  15,075-16,700 at 40, radius-4 splash, three Tainted **[C]** cells, **[E]** product (mastery multiplying is **[H]**).
  PD2's best pets at 40 hit for 3.3k-8.6k (section 7.1). A Tainted build is near full power on about 35 hard points;
  PD2 summoners spend 60-80.
- **H3. Bind Demon meets PD2's bestiary.** A target needs a row in D2R's monpet.txt (179 rows, none PD2-only), so PD2-only
  map monsters and Lucion's spawns cannot be bound **[C]** static decode, `mechanics.md` X1. The bound demon
  persists across games **[C]** `docs/upstream-requests/drafts.md`, gains +370/670% damage and +525/1,025 flat damage,
  and its four affix tiers (Extra Strong, Extra Fast, Spectral Hit, Aura Enchanted) unlock on soft level **[C]**
  `skills.txt:Bind Demon/calc2-5`, `monumod.txt:5,6,27,30`. The champion/unique gates, bind chance and health cap are monpet.txt data, not engine
  code: keep D2R stock values (owner, 2026-12-06). PD2 precedent exists: Revive raises 8 map monsters at +1000-1600% damage
  **[C]** `skills.txt:Revive`, so the mechanic is not foreign.
- **H4. Outside the curse system** (root cause 3). Sigil Lethargy's -50% also reaches bosses and prime evils
  (`aurafilter=3`) **[C]**. PD2's Decrepify is `-min(19+lvl,60)` **[C]** `skills.txt:Decrepify`.

**Medium**

- **M1. Goatman has no endgame.** 1,189-1,414 per hit at 20, 2,149-2,554 at 40 **[E]**. Its 25% crushing blow is near
  useless on bosses under PD2's formula (divisor 70+ on prime evils) **[C]** `plugin/core-rules/item/crushing_blow.cpp`.
- **M2. Synergy shapes.** Hex Bane 35%/level from three skills, one of them Consume in another tree; Eldritch Blast
  50%/level from two; Mirrored Blades' formula reads an empty `Param8` and does nothing; Echoing Strike's synergies
  scale only its small flat damage **[C]** `skills.txt:<skill>/EDmgSymPerCalc, DmgSymPerCalc`. PD2's largest is 26%.
- **M3. Unknown multipliers.** Echoing Strike's echo split, Mirrored Blades' per-blade share, cloud stacking for
  Miasma, how many demons Blood Boil erupts. Each could be a 3-10x swing and none can be read from data.
- **M4. Mana.** The Warlock has 1.5 mana per level against 3 for PD2's Sorceress, Necromancer and Druid **[C]**
  `charstats.txt/ManaPerLevel` (6 against 12, in fourths), while its spells cost more (section 7.6). PD2 raised mana per
  level for every class in Season 14 **[W]**; the Warlock row was never touched.
- **M5. Two-handed weapon plus grimoire.** `charstats.txt:Warlock/TwoHandedOffHandRestrictItemType=grim` **[C]**;
  3.2 notes confirm a two-hander is held in one hand only with a grimoire **[W]**. A caster can pair a +5 staff with a
  +2 grimoire. Total +skills still lands inside PD2's class range (section 6).

**Low, certain (defects)**

- Flame Wave's burning ground spawns `meteorfire`, which the merge replaced with PD2's Meteor row **[C]**
  `missiles.txt:flamewavefire/SubMissile1, meteorfire`.
- Grimoire automagic group 306 collides with PD2's unused "Medium" row: 1 roll in 19 is -5% move speed **[C]**
  `automagic.txt:Medium`, `armor.txt:wa1-waf/auto prefix`.
- Cleave's arc is 348 degrees at level 19 and 240 at level 20 **[C]** `skills.txt:Cleave/calc5`.
- Unclosed parenthesis in `Summon Goatman/passivecalc3` and `Summon Tainted/passivecalc2`; pierce-immunity stat listed
  twice on Goatman, Defiler and Bind Demon **[C]**.
- Abyss tooltip says 2 s cooldown, data says 1.2 s; Blood Boil tooltip radius 5/6/7 against data 6/9/12 **[C]**
  `skilldesc.txt:abyss/dsc2calca2`, `skills.txt:Abyss/localdelay`, `skilldesc.txt:blood boil/desccalca3`.

**Not problems** (checked and cleared)

- Ring of Fire against Nova (section 7.2). Demonic Mastery's pet-count pace, 2 at 5 and 3 at 10, matches Golem
  Mastery's one per 5 points **[C]**. The +10%/level fire mastery it gives the Tainted is PD2's own Skeleton Mastery
  convention for mages **[C]** `skills.txt:Skeleton Mastery`. Total +skills budget. Levitate is weaker per level than
  PD2's Blade Mastery (101% against 123% damage at 20) **[C]**.

---

## 2. PD2 comparative baseline

### 2.1 Conventions, as evidenced in PD2's own rows

| Convention | PD2 evidence | Warlock today |
|---|---|---|
| Damage synergies: 1-3 sources, 2-26% per level (most 6-20), 360-900% in total | 111 PD2 rows scanned: Fire Ball 2x15, Combustion 2x12, Meteor 3x6, Bone Spear 3x15, Zeal 20, Raven 8 **[C]** | Hex Bane 3x35, Eldritch Blast 2x50, Tainted Fire Ball 1x20 on a pet |
| Melee synergies go on damage %, not flat damage | Sacrifice, Zeal, Frenzy, Concentrate **[C]** | Echoing Strike's go on flat damage only |
| Counts, caps and strong pets need hard points | Golem Mastery, Revive, mages, Grizzly `blvl>19` **[C]** | Only demon count and four synergies |
| One mastery per family, soft-scaling | Skeleton Mastery, Golem Mastery **[C]** | Demonic Mastery plus Blood Oath as a second |
| Big AoE and absorb armors carry cooldowns | Combustion 63 frames, Fire Wall 38, Blaze 50, Meteor 13, Bone Armor 50, Cyclone Armor 50 **[C]** `/localdelay` | Psychic Ward none |
| A warp costs a cooldown, life, charges or a debuff | Dragon Flight, Blood Warp, Enigma Blink, Teleport **[C]** | Blade Warp 0.8 s flat |
| Enemy debuffs are curses: one slot, resistible | `curse=1` on every PD2 curse state **[C]** | No Warlock state |
| Slows are capped per skill | Decrepify `min(...,60)`, Holy Freeze dm(25,60), Clay Golem dm(0,25) **[C]** | Lethargy flat 50 |
| Percent-life damage is small | Corpse Explosion 5-10%, Hell Static floor 85% **[C]**; Static Field 25% to 8% in S14 **[W]** | Sigil Death 70-120% |
| Crushing blow weak on bosses | Divisor 8 normal, 70+ prime evil, x1.5 missile **[C]** `crushing_blow.cpp` | Applies already (generic rule) |
| Leech halved on missile and area hits | **[C]** `plugin/core-rules/skill/leech.cpp` | Applies already |
| Resist cuts halved on immunes, pierce never breaks an immunity | **[C]** `plugin/core-rules/skill/common.h` (`ImmuneHalved`); **[W]** wiki | Apocalypse's path unknown **[H]** |

### 2.2 Reference builds

Tier is the community's Season 14 solo-clear list (hiimpd2.com/solo, read 2026-12-04) **[W]**. It is the only dated
tier source found and it publishes clear times, not DPS.

| Warlock tree | Reference in `warlock.md` | S14 tier of the reference | Note |
|---|---|---|---|
| Demon | Druid summoner | Decent | Mid-low pack. Fits the "mid-pack" target. |
| Eldritch | Sacrifice Paladin | **Top** (3:57-7:02) | The target says mid-pack. "Within 20% of Sacrifice" now means top tier. The owner kept Sacrifice as the reference (D1). |
| Chaos | Combustion Sorceress | Top (2:47) | Fits the "top tier" target. |

Other anchors used below: Necromancer summoners (Good/Decent), golems (Good), Frenzy (Good), Zeal (Decent), Blade Fury
(Good), Nova, Fire Ball, Meteor, Bone Spear and Bone Spirit (Top), Desecrate **[W]** tiers, **[C]** numbers.

### 2.3 Power targets by stage

Stage definitions used in this document: **starter** = main skill at level 10, no +skills; **midgame** = main skill 20
plus synergies under way (level 20-30 columns); **endgame** = 20 hard points plus 15-20 from gear (level 35-40),
matching the gear tier in `warlock.md` ("Endgame gear").

| Role | Starter | Midgame | Endgame | Source |
|---|---|---|---|---|
| Summoner army, damage per round (all pets hit once) | not resolved (Normal pet rows not modelled) | Druid ~11k, 5 Clay Golems ~26k | Druid ~43k, 8 fire mages ~28k, 5 Clay Golems ~36k | **[E]** from section 7.1 |
| Caster nuke, per cast | Fire Ball ~250 (Fire Bolt 10, mastery 1) | Fire Ball 2.9k, Nova 1.3k, Bone Spear 1.9k | Fire Ball 11.2k, Nova 4.1k, Bone Spear 9.5k | **[E]** |
| Melee, weapon multiplier per action | - | Sacrifice 18.5x, Zeal 30x (3 hits), Frenzy 28x | 24.5x, 45x, 38x | **[E]** section 7.3 |
| Absorb armor | - | Bone Armor 806, Cyclone 735, 2 s cooldown | 1,076 / 1,125 | **[C]** |
| Enemy slow | - | Decrepify -39% | -59%, cap -60 | **[C]** |

The acceptance test stays the one in `warlock.md`: kill time on a fixed Hell pack and one boss against the reference
build on the same gear tier; mid-pack is within about 20%, top tier is at or faster than the reference.

---

## 3. Skill-by-skill proposal

Each row gives current behaviour, the problem, the change and the reason. "Lever" rows are pre-agreed responses to a
measurement, used only if the tree's acceptance test lands outside its band. All changes are data-only unless marked
**ENGINE**. Values are level 1 / 10 / 20 / 30 / 40.

### 3.1 Demon tree

| Skill | Current **[C]** | Problem | Proposal | Why |
|---|---|---|---|---|
| **Summon Goatman** (373) | Hell body 275 life, 230-275 damage. Damage % 10/level own + Demonic Mastery. 1.2-1.4k per hit at 20, 2.1-2.6k at 40 **[E]**. Crushing blow 5% + 1% per Death Mark point. Cooldown 0.6 s. | Dead as an endgame pet (M1). | Own damage `Param5/6` 10/10 to **15/15**. New synergy **+12% per hard point of Summon Tainted and Summon Defiler** (`Param13=12`). Cooldown 15 to **25** frames. Remove the duplicate pierce stat and close the formula. Result: 2.5-3.0k at 20, 3.7-4.4k at 40 **[E]**. | Three Goatmen at 40 go from ~7k to ~12k per round before their Frenzy, against the Druid's ~43k and five golems' ~36k. Pet-to-pet synergies are the Druid pattern. PD2's strong pets have 1 s or 2 s cooldowns (`Clay Golem/localdelay=25`). |
| **Demonic Mastery** (374) | +10% damage, +10% Tainted fire mastery, +25 attack rating per level; attack speed to 25; demons 1/2/3 at 0/5/10 hard points. | None. Already PD2-shaped. | **No change.** | Count pace equals Golem Mastery. Soft mastery equals Skeleton Mastery. |
| **Death Mark** (375) | Demon teleports to the target; target -715 defense and +43 flat damage taken at 20; 0.8 s cooldown. Synergies to Goatman crushing blow and Bind chance. | None. A working one-point utility and synergy. | **No change.** Note: data says +1% Bind chance per point, 3.2 notes say 0.5% **[W]**; check G11. | Meets the "no dead skills" bar as utility. |
| **Summon Tainted** (376) | Fire Ball: see H2. Party fire-resist aura 61-65%. | Too weak at 20 against PD2 armies, too strong at 40; cheap. | `Tainted Fire Ball`: synergy `Param8` 20 to **8**, sources **Blood Boil + Summon Goatman**. `EMinLev4/5` 48/50 to **38/36**, `EMaxLev4/5` 50/55 to **40/38**. Cooldown 15 to 25. Close the formula. Result: 1,550-1,865 / 5,190-5,810 / 10,270-11,260 at 20/30/40 (now 1,845-2,220 / 7,060-7,860 / 15,075-16,700) **[E]**. | -16% at 20, -32% at 40. Three balls at 40 are ~32k per volley with splash, between eight fire mages (~28k) and the Druid (~43k single target). Full value now needs Goatman 20 as well: about 100 hard points for the build, like PD2's summoners. |
| **Summon Defiler** (377) | Support pet, 50% block. Health Link ties up to 5 **enemies** and shares 53-58% of damage among them (`aurafilter=33027`). | Probably immune to all four elements with Blood Oath **[H]**. | No change to the skill. Resists handled under Blood Oath. Cooldown 15 to 25. | Health Link does not protect the player **[C]** filter. It is the tree's AoE amplifier and stays. |
| **Blood Oath** (378) | Passive. 3/20/25/27/28% of the player's damage taken is split evenly across up to 3 demons, each taking redirect / count, unresisted. Demon life +50+35/level, resists +14/55/67/72/75, damage reduction 2-11%. | One-point wonder (C2). A second mastery. Possible pet immunities. | Redirect `calc1` to **`min(blvl,20)`** (1% per hard point). Life `Param5/6` 50/35 to **25/15**. Resist `Param8` 79 to **50** (+10/35/42/46/47). | The redirect is the tree's identity and stays, but 20% now costs 20 points. Demon life becomes 2.96k at 20 and 5.7k at 40 (now 4.07k / 7.9k) **[E]**, the size of PD2's Grizzly and Clay Golem. No demon gains a new immunity. |
| **Engorge** (379) | Eat a corpse: demons heal 49%, +53% life steal at 20 (93% at 40, uncapped), +34 attack speed, 62 s. | Uncapped; full value from one point. | Life steal `Param11` 15 to 10 and **`min(ln21,50)`**: 10/28/48/50/50. | PD2's Life Tap is in the same range: 8 + 2 per level by its params, 46 at 20 `skills.txt:Life Tap/Param5-6` (how the engine reads them is **[H]**). |
| **Blood Boil** (380) | Demons erupt: 970-1,290 physical + the same in fire at 20, 2.8-4.1k each at 40; 5% demon life; 8.5-13.5 mana; **no cooldown**. | A spammable nuke if all three demons erupt **[H]**. | **`localdelay=25`** (1 s). Fix the radius tooltip. | PD2 puts cooldowns on its big AoE. At 1 s it is ~6.6k AoE per second at 20 if all three erupt, in Fire Ball's range **[E]**. Lever: if only one demon erupts, remove the cooldown again. |
| **Consume** (381) | Sacrifice a demon: +5..44% life (linear), +15-44% run speed, 40 s + 20 s/level. The extra per-demon bonus is monpet.txt data (`consumestat/consumecalc`). | +25% life for 7 minutes from one point plus gear. | Life to **`par3 + blvl`**: 6% at 1 point, 25% at 20. Per-demon bonus: keep D2R stock values (owner, 2026-12-06). | Hard points buy the life. Run speed is already diminishing. |
| **Bind Demon** (382) | Channel 19.5-34 mana/s; 20-61% chance; +85..670% damage, +50..1,025 flat; affix tiers at soft level 5/10/15/20. | H3. | Affix gates `calc2-5` to **`blvl`**. Champion/unique gates, chance and health cap: keep D2R stock values (owner, 2026-12-06). | Matches 3.2's own direction (hard points for champion/unique tiers **[W]**). Targets are limited to monpet.txt rows (X1). |

### 3.2 Eldritch tree

| Skill | Current **[C]** | Problem | Proposal | Why |
|---|---|---|---|---|
| **Levitate** (383) | Passive, any weapon: +101% damage, +135% attack rating, 29% crit at 20; weapon requirements -40% at 20, cap -50% at 25. | None on its own. | **No change.** Check G7 for what the requirement cut covers. | Weaker than Blade Mastery but universal. Two-hander handling is in `charstats.txt`, not here. |
| **Cleave** (391) | +115% at 20, +10%/level from Mirrored Blades, Hex Purge, Eldritch Blast (715% full); arc `(lvl>=20)?20:lvl+10` x 12 degrees. | Arc defect. Otherwise the one PD2-shaped melee row. | Arc to **`min(lvl+10,20)`** (240 degrees from level 10). | 8.2x weapon per target in the arc at 20 against Sacrifice 18.5x single target **[E]**; with a two-hander (about twice the base damage) that is level with PD2 melee. Tune after the test. |
| **Hex Bane** (385) | Weapon enchant. +65-87 magic per hit at 20, x22 with synergies (Consume, Hex Purge, Mirrored Blades at 35%) = 1,430-1,925. Enemy defense -30..-50%, attack rating -25%. | Synergy size and a cross-tree source (M2). | Synergy to **12%** from **Hex Purge, Eldritch Blast, Mirrored Blades**. Base cells x2.68: `EMin` 24, levels 8/19/29/40/51; `EMax` 43, levels 13/24/35/46/56. Full-synergy value unchanged (1,427-1,911 at 20) **[E]**. | Endpoint-neutral restructure. Lever: if the flat magic lands once per echo hit (check G1), cut the base, not the synergy. |
| **Hex Purge** (389) | +10..30% attack speed. Explosions 710-925 magic at 20 with synergies, chance **69% + 0.5%/level** (78.5% at 20), up to 3 per target. | None. | **No change.** | The speed hex of the three. (An earlier reading of 7% chance used the wrong formula legend; `ln21` is Param11/12.) |
| **Hex Siphon** (386) | Enemy damage **-33% flat**; life and mana per kill 1/level + Engorge. | One-point wonder (C2). Cross-tree synergy. | Enemy damage to **`-(10 + blvl)`**: -11% at 1 point, -30% at 20. Per-kill synergy from Engorge to **Hex Bane**. | PD2's Weaken is -29% at 20 `skills.txt:Weaken`. |
| **Psychic Ward** (387) | Absorb 205 at 20 + 15 per hard point of Levitate and Cleave (805 full, 1,005 at 40). Stuns each melee attacker 3.1 s. **No cooldown.** State group 1 (exclusive with the Sorceress armors). | C2. | **`localdelay=50`**. Stun `Param1/2` 37/85 to **15/40** (0.7 / 1.3 / 1.4 / 1.5 / 1.5 s). | Bone Armor and Cyclone Armor both have `localdelay=50` and pools of 806 / 735 at 20. The pool is already PD2-sized. Damage types absorbed: check G4. |
| **Echoing Strike** (388) | Thrown echoes that pierce and return. 90.6% weapon damage, +125% at 20. Echoes 1-5 by Mirrored Blades hard points; the table splits damage so the total stays ~100%. Synergies touch flat damage only. Cast-animation skill. | Real output unknown (M3). Crushing blow and on-strike effects reportedly do not apply; steal, crit and hex damage do **[W]**. | **No numeric change before check G1.** Levers: (a) above band: `SrcDam` 116 to **96** (Blade Fury's 75%) and Hex Bane base; (b) below band: move the 5%/level synergies from flat damage onto `calc1` at **8%/level**. | Echo count on hard points is already PD2-shaped. 2.04x weapon per cast at 20 by the table; up to 20x if the engine ignores the split **[H]**. Changing numbers blind would be guessing. |
| **Blade Warp** (390) | See H1. | H1. | **`localdelay = max(51 - lvl, 25)`**: 2.0 s at 1, 1.24 s at 20, 1.0 s from 26. Synergy 24% is in PD2's range; keep. If check G6 shows it ignores no-teleport rules, report it to the owner: no engine rule is planned (D4). | Exact parity with Dragon Flight, PD2's other weapon-class warp. |
| **Eldritch Blast** (384) | 40-80 s buff; magic nova every 1.2 s, 107-111 at 20, x21 with Blade Warp and Hex Purge at 50% = 2,247-2,331; 5% life and mana steal. | Synergy size (M2). | Synergy to **20%**. Base cells x2.33: `EMin` 5, `EMax` 14, levels 7/14/21/35/40. Full-synergy value unchanged (2,250-2,331 at 20) **[E]**. | 800% total is PD2's top band (Inferno 800, Desecrate 880). Who the nova hits: check G5. |
| **Mirrored Blades** (392) | 2-5 blades by soft level, 109% each at 20, +26% attack speed. Synergy formula dead (`Param8` blank). | Capstone with no synergy; per-blade share unknown. | Blade count `calc5` to **hard points** (`min(2 + blvl/5, 5)`). Synergy after check G3: add **+3% per hard point of Blade Warp and Echoing Strike** to `calc6` if reading A (share) holds. | Count on hard points is the PD2 rule. 5.45x weapon per swing at 20 on reading A, 10.45x on reading B **[E]**; Zeal is 30x. |

### 3.3 Chaos tree

| Skill | Current **[C]** | Problem | Proposal | Why |
|---|---|---|---|---|
| **Miasma Bolt** (395) | Bolt 110-125, cloud 342-531 per second at 20 for up to 6 s with full synergies; 11.5 mana; no cooldown. | Stacking across casts unknown (M3). | **No change before check G15.** Lever: if clouds stack, cloud synergy (`Param9`) 20 to 8. | One cloud is below Bone Spear's rate; fifteen stacked would be ~6.8k per second **[E]**. |
| **Ring of Fire** (394) | Ring of 16/32 missiles, 760-875 at 20 with synergies, up to +50% at the edge; 17.5 mana; no cooldown. | None found. | **No change.** Check G14 (explosion multi-hit, hit-recovery lock **[W]**). Lever: if a large target takes 2+ hits per cast, `sHitPar1` explosion radius to 0. | 0.5-0.9x PD2's Nova per cast at equal level and equal mana (section 7.2). |
| **Sigil Lethargy** (393) | Ground zone 5-44 s, radius 4/6/8. **-50% move and attack speed flat**, defense -33% -1/level, 4 mana. Works on bosses. Not a curse. | C2, H4. | Slow to **`-min(par7 + lvl, 45)`** with `Param7=15`: 16/25/35/45/45. Defense floor -60. Not a curse (D3). | Decrepify is -39% at 20 and capped at -60, and it slows bosses in PD2. Lethargy stays stackable with a curse, so its cap sits below Decrepify's. |
| **Sigil Rancor** (396) | Monsters in the zone: 75% enrage (Confuse's function), +145% damage, +24% attack speed at 20. | Likely harmful: the un-enraged quarter hits harder; Sigil states are not curse states, so they keep full uptime in Hell **[C]**. | Enrage `calc1` 75 to **100** (PD2 Confuse). | Smallest change that removes the downside. If it also buffs the player's demons **[H]**, that is a fair summoner use; it adds to damage %, it does not multiply. |
| **Miasma Chains** (399) | Up to 10 chained targets; cloud 1,269-1,314 per second at 20 for 6 s; 14 mana; no cooldown. | As Miasma Bolt. | As Miasma Bolt (same lever). | Per target it matches Desecrate (4,500 over 3 s) **[E]**. |
| **Flame Wave** (398) | Wall 13 wide; impact 1,631-1,848 at 20; burn 560-750/s for 3 s by tooltip; 0.6 s cooldown. | Burn defect. | New missile row `flamewaveburn`, a copy of D2R's `meteorfire`; point `flamewavefire` and `flamewavelingerfire` `SubMissile1` at it. | Restores the 93847 baseline that the merge broke. Which row deals the burn is check G17. |
| **Enhanced Entropy** (397) | Passive: cloud duration to 6 s, cloud radius 2/3/4, Abyss radius to 11, chain layers by hard points. | None. | **No change.** | A utility mastery; its caps are already in the data. |
| **Sigil Death** (400) | See C1. | C1. | Explosion `Param1/2` 70/120 to **5/10**. Execute `calc1` to **`5 + blvl*2/5`** (5% at 1 point, 13% at 20); tooltip reads `clc1`. Champions, uniques and superuniques use `calc2` (10%), untouched; bosses and prime evils are excluded. | PD2's Corpse Explosion values. A 13% execute is worth about +15% damage against trash, which is fair for 20 points. Lever: explosion up toward 10/20 if fire clears fall below the band. |
| **Apocalypse** (401) | Radius 13/15/17; 4,425-4,875 at 20, 13.1-15.4k at 40; 1.8 s cooldown; fire resist -(4+level), cap -40 at 36. Not a curse. | Stacks with Lower Resist and Conviction; immune handling unknown **[H]**. | **No numeric change.** It stays outside the curse slot. If G16 shows it breaks immunities at full value, report it to the owner: no engine rule is planned (D4). | The Warlock has no fire mastery; Fire Mastery gives the Sorceress +96-176% and 30 pierce. -40 is this tree's substitute and PD2 already stacks mastery pierce, Conviction and Lower Resist. |
| **Abyss** (402) | Ticks 625-900 every 12 frames for 2 s, then explodes; 3.7-4.5k per cast at 20; `localdelay=30`, tooltip 50. | Tooltip mismatch. | **`localdelay` 30 to 50**: a real 2 s cooldown, as the tooltip says (D9). | Owner decision. Sustained damage drops from 3.1-3.7k to 1.9-2.2k per second at 20 **[E]**; PD2's big AoE carries cooldowns (Combustion 2.52 s). |

### 3.4 Class row

| Row | Current **[C]** | Proposal | Why |
|---|---|---|---|
| `charstats.txt:Warlock/ManaPerLevel` | 6 (1.5 per level) | **9** (2.25 per level) | PD2 S14 raised every class by a third to a half (Sorceress, Necromancer, Druid now 12; Paladin 8) **[C]** values, **[W]** change. The Warlock's rotations cost 2-3x a PD2 caster's (section 7.6). |

---

## 4. Synergy and skill investment redesign

**Rules applied across all three trees**

1. A skill's own numbers may scale with soft level. Anything it gives *another* skill, and every count, cap or
   player-defensive value, reads hard points.
2. Two or three synergy sources, in the same tree, 8-20% per level, on the value the build actually scales.
3. Sigils and hexes stay outside PD2's curse slot (D3). In exchange their values scale with level or hard points and
   are capped below the curse they resemble. Only one hex is active at a time (state groups 6 and 7 **[C]**).
4. Cooldowns where PD2 has them: warp, absorb armor, strong pets, pet nuke.

**Originally proposed synergy map** (arrows point from the source to the skill it boosts; all per hard point)

| Tree | Main skill | Sources | Was |
|---|---|---|---|
| Demon | Summon Goatman damage | Summon Tainted 12%, Summon Defiler 12% | none |
| Demon | Tainted Fire Ball | Blood Boil 8%, Summon Goatman 8% | Blood Boil 20% |
| Demon | Blood Boil | Engorge 20% (physical), Blood Oath 20% (fire) | same |
| Demon | Goatman crushing blow, Bind chance | Death Mark 1% | same |
| Eldritch | Cleave | Mirrored Blades, Hex Purge, Eldritch Blast 10% | same |
| Eldritch | Hex Bane | Hex Purge, Eldritch Blast, Mirrored Blades 12% | Consume, Hex Purge, Mirrored Blades 35% |
| Eldritch | Hex Purge | Hex Bane, Eldritch Blast 10% | same |
| Eldritch | Eldritch Blast | Blade Warp, Hex Purge 20% | 50% |
| Eldritch | Blade Warp | Echoing Strike, Mirrored Blades 24% | same |
| Eldritch | Psychic Ward pool | Levitate, Cleave +15 | same |
| Eldritch | Echoing Strike | echo count from Mirrored Blades; damage lever pending | flat-only 5% |
| Chaos | Ring of Fire, Flame Wave, Apocalypse | each from the other two, 10-15% | same |
| Chaos | Miasma Bolt, Chains, Abyss | each from the other two, 10-20% | same |

The proposal would have removed Hex Bane's Consume synergy and Hex Siphon's Engorge synergy, and kept Hex Purge's
Sigil Death chance (1% per point). The [owner's decision on #2989](https://github.com/synpoox/pd2-resurrected/issues/2989#issuecomment-7470656276)
kept the existing Hex Bane, Eldritch Blast and Hex Siphon synergies.

**Hard points to reach a build's listed power**

| Build | Today | After | PD2 comparison |
|---|---|---|---|
| Tainted summoner | ~35 (Demonic Mastery 10, Blood Boil 20, prerequisites) | ~100 (Tainted, Goatman, Blood Boil, Demonic Mastery, Blood Oath) | Druid summoner ~100, Necromancer 60-80 |
| Defensive splash (redirect, Siphon, Lethargy, Ward, Consume) | ~12 for near-full value | ~12 buys 1% redirect, -11% damage, -16..36% slow by level, Ward on a 2 s cooldown, +6% life | Bone Armor 20 + two synergies for 806 |
| Mobility | 1 point, 0.8 s | 1 point 2.0 s; 20 points 1.24 s; 26 with gear 1.0 s | Dragon Flight identical |
| Bind Demon, all affix tiers | 1 point + 19 from gear | 20 points | Revive: 8 at 20 hard points |

---

## 5. Build viability assessment

Intended archetypes after the change. "Reference" is the PD2 build used in the acceptance test.

| # | Archetype | Core skills | Strengths | Weaknesses | Gear it needs | Endgame role |
|---|---|---|---|---|---|---|
| 1 | **Tainted summoner** (Demon endgame build) | Summon Tainted, Summon Goatman, Blood Boil, Demonic Mastery, Blood Oath; one Defiler for Health Link | Ranged splash army, safe, party fire resist | Fire immunes (138 Hell rows; Sunder charms are cut) **[C]**; three bodies do not hold a line; pets are removed on uber entry **[C]** `plugin/core-events/uber_entry.cpp` | +Demon skills (grimoire, amulet, skillers), fire pierce, Infinity on a merc or self | Maps: mid-pack. Bosses: fair. Ubers: weak (resummon inside, bound demon lost) |
| 2 | **Goatman pack + bound champion** | Summon Goatman, both synergy summons, Death Mark, Bind Demon | Physical and magic (Berserk), crushing blow on trash, immune-proof | Lowest clear speed of the class; melee pets | Same, plus Sigil Rancor as a one-point | Maps with fire immunes, leveling |
| 3 | **Echoing Strike** (Eldritch endgame build) | Echoing Strike, Mirrored Blades, Levitate, Hex Bane and its synergies | Ranged piercing "melee", mixed physical and magic | No crushing blow or on-strike effects **[W]**; mana-hungry; needs cast rate and a weapon | Two-hander plus grimoire, cast rate, mana steal | Maps: target mid-pack (D1) |
| 4 | **Cleave / Mirrored Blades bruiser** | Cleave, Mirrored Blades, Hex Purge, Eldritch Blast, Levitate, Psychic Ward | Real melee with PD2 splash on Cleave **[H]**, Ward and Siphon | Short reach, Ward on cooldown | Two-hander with splash, attack speed, leech | Bossing and tight maps |
| 5 | **Fire** (Chaos endgame build) | Ring of Fire, Flame Wave, Apocalypse; sigils at one point or Sigil Death 20 | Screen-wide AoE, -40 fire resist for itself, pets and party | Fire immunes; lower single-target than a Fire Ball Sorceress; mana | +Chaos skills, cast rate, fire pierce, mana | Maps: top tier. Bosses: mid |
| 6 | **Miasma / Abyss** | Miasma Chains, Miasma Bolt, Abyss, Enhanced Entropy | Magic damage (33 immune rows against 138 for fire) **[C]**, damage over time while moving | Slow single target; depends on check G15 | +Chaos skills, magic pierce (Ars Dul'Mephistos, Hellwarden's Will) | Maps: second build, no target in `warlock.md` |
| 7 | **Hexer hybrid** | Eldritch Blast, a hex, Sigil Lethargy, plus one damage line | Party utility, steal aura | Low damage by itself | Flexible | Support, no target |

No single build gets everything: the redirect, the slow and the warp now cost 20 points each, so a fire Warlock that
wants all three gives up its second synergy. D2R players also run a bow hex build **[W]** (maxroll.gg); it needs no
change and has no target.

Dead skills after the change: none expected. Sigil Rancor is the one to confirm in the Chaos play session.

---

## 6. Itemization proposal

Inventory **[C]**: 15 grimoire bases (`armor.txt:wa1-waf`, type `grim`, a `shld`, Warlock-only); uniques Measured Wrath,
Ars Dul'Mephistos, Ars Tor'Baalos, Ars Al'Diablolos (`uniqueitems.txt`); the RotW uniques Dreadfang, Wraithstep,
Bloodpact Shard, Hellwarden's Will, Sling, Opalvein, Entropy Locket, Gheed's Wager; set Horazon's Splendor
(`sets.txt`, `setitems.txt`); runeword Vigilance (`runes.txt:Runeword181`, any 2-socket shield); tree and class affixes
(`magicprefix.txt` ids 699-711 area and WL1's 1042-1046); three skiller grand charms; Warlock charge suffixes.
Corruptions and the shield crafts already reach grimoires because their recipes name `shld` **[C]** `cubemain.txt`.

| # | Item | Finding **[C]** | Proposal | Deviation row needed |
|---|---|---|---|---|
| I1 | Grimoire automagic | Group 306 shared with PD2's unused "Medium" (-5% move speed) | Move the eight grimoire rows and `armor.txt` `auto prefix` to a free group (328) | No (D2R-only rows) |
| I2 | Rare-only +3 tree affixes (ids 1044-1046) | Roll on daggers and grimoires | **Withdrawn.** PD2's Druid rows list clubs and pelts, so a weapon plus a class item has PD2 precedent **[C]** `magicprefix.txt:Communal, Gaea's, Keeper's` | - |
| I3 | Grimoire sockets | `gemsockets=2` on all 15; Necromancer heads have 3 from exceptional | Exceptional and elite to **3** (D6, approved) | No |
| I4 | Dreadfang | No melee splash; PD2 puts `splash` on its melee uniques (223 rows) | Add `splash` | No |
| I5 | Ars Al'Diablolos | +2 Chaos and +3-5 Apocalypse: +5-7 to one skill from the off-hand; best PD2 head gives 2-3 per tree | Apocalypse to **+1-3** (D7, approved) | No |
| I6 | Horazon's Splendor | Full set: level 30 Enchant oskill, +350% damage, 100% magic find, +50 all resist, +3 skills; 2 pieces -25% enemy fire resist. Highest PD2 oskill found is 18 | Enchant to **18**, 2-piece pierce to **15** (D7, approved) | No |
| I7 | Charge suffixes | List `head` (Necromancer) but not `grim` | Add `grim` | No |
| I8 | Tree affixes on throwing knives | Chaos and Demon rows lack `etype=tkni`; Eldritch has it | Add `tkni` | No |
| I9 | Grimoire skill rolls | Grimoires keep D2R's roll; PD2 classes use a level-gated list (`docs/features/core-rules/item-rules.md`) | **ENGINE**, later, not in this epic: a Warlock list in the existing staffmods rule (D8) | - |

**Kept as they are**

- Two-handed weapon plus grimoire. It is the class's weapon identity and total +skills stays in PD2's range: about
  33-34 to one tree one-handed and 35-36 with a +5 staff, against Sorceress 32-34, Druid 34-35, Necromancer 36-38
  **[E]** (hand-built model). The matched-gear test will show whether full two-hand damage plus an off-hand needs a
  trim; the lever is `charstats.txt:Warlock/TwoHandedDamageAsOneHanded`, whose effect is **[H]**.
- Hellfire Torch and Spirit Ward rolling class 0-7 (logged deviation), Annihilus, skillers, class affix frequencies
  (WL1 matched PD2's x10 rule), Vigilance, the three other elite grimoires and Measured Wrath (in budget against
  PD2's heads).

**Not proposed now**

- New Warlock uniques, a class weapon type or class runewords. PD2 gives the Necromancer 7 heads and Trang-Oul's, the
  Druid 9 pelts, the Sorceress 6 orbs and Tal Rasha's; the Warlock has 4 grimoires and one set. That is a real coverage
  gap, but new items are scope the brief excludes and they depend on the balance pass landing first.
- Sunder charms stay cut (#2299). Consequence to accept: fire and magic immunes are a wall for the single-element
  Warlock builds, as they are for PD2's own.

---

## 7. Quantitative comparison

All **[E]**: tooltip-level from the tables, Hell, no gear bonuses, full synergies at 20 hard points each.

### 7.1 Pets (damage per hit; life)

| Pet | Count at 20 / 40 | Life 20 / 40 | Per hit 20 / 40 |
|---|---|---|---|
| Raven | 12 / 15 | 20-32 | 0.5k / 3.3-3.5k (5 hits each) |
| Spirit Wolf | 6 | 1.3-1.7k / 2.5-3.2k | 0.7-1.1k / 2.8-3.4k |
| Dire Wolf | 3 | 1.6-2.0k / 3.0-3.8k | 1.4-1.6k / 5.8-6.6k |
| Grizzly | 1 | 3.0-4.1k / 4.3-5.9k | 1.2-1.4k / 5.5-5.9k |
| Skeletal Mage (fire) | 8 | 1.3k / 3.9k | 0.6-0.7k / 3.4-3.7k |
| Clay Golem | up to 5 | 3.5k / 6.0k | 4.4-6.2k / 6.0-8.6k |
| **Goatman, now** | 3 shared | 4.1k / 7.9k | 1.2-1.4k / 2.1-2.6k |
| **Goatman, proposed** | 3 shared | 3.0k / 5.7k | 2.5-3.0k / 3.7-4.4k |
| **Tainted, now** | 3 shared | 4.3k / 8.4k | 1.8-2.2k / 15.1-16.7k splash |
| **Tainted, proposed** | 3 shared | 3.1k / 6.0k | 1.6-1.9k / 10.3-11.3k splash |

Army per round at 40: Druid ~43k (melee, single target); 8 fire mages ~28k; 5 Clay Golems ~36k; 3 Tainted now ~48k,
proposed ~32k with splash; 3 Goatmen now ~7k, proposed ~12k before Frenzy's attack speed. Not modelled: attack frames,
AI cast rates, how monster damage % and flat damage combine **[H]**.

### 7.2 Casters (average per cast; sustained at 2.5 casts per second or the cooldown)

| Skill | 20 | 40 | Cooldown | Sustained at 20 |
|---|---|---|---|---|
| PD2 Fire Ball (with Fire Mastery) | 2,922 | 11,167 | none | 7.3k single target |
| PD2 Nova (with Lightning Mastery) | 1,304 | 4,121 | none | 3.3k ring |
| PD2 Combustion | 1,995 | 7,132 | 2.52 s | 0.8k |
| PD2 Meteor | 2,051 | 7,395 | 0.52 s | 3.9k + burn |
| PD2 Bone Spear / Bone Spirit | 1,860 / 3,545 | 9,490 / 13,065 | none | 4.7k / 8.9k |
| PD2 Desecrate | 4,500 over 3 s | 24,300 | none | - |
| **Ring of Fire** | 818-1,227 | 2,093-3,139 | none | 2.0-3.1k ring |
| **Flame Wave** impact | 1,740 | 4,630 | 0.6 s | 2.9k + burn |
| **Apocalypse** | 4,650 | 14,220 | 1.8 s | 2.6k screen-wide |
| **Abyss** | 3.7-4.5k | 11.6-13.9k | 2.0 s (was 1.2 s) | 1.9-2.2k (was 3.1-3.7k) |
| **Miasma Chains** cloud | 1.3k/s per target, 6 s, 10 targets | 4.0k/s | none | depends on G15 |

Fire rotation (one Apocalypse, two Flame Waves, Ring of Fire in the gaps): about 5.3k per second at 20 and 15k at 40,
all of it area damage, before resistance. A Sorceress with Fire Ball and Combustion: about 8k and 31k, single target
with a small splash, and her mastery adds 30 pierce where Apocalypse adds up to -40. So the fire Warlock should clear
packs at least as fast and kill bosses slower. That fits "top tier at mapping" and needs no numeric change before the
test. The fire numbers are unchanged by this proposal except Sigil Death.

### 7.3 Melee (weapon-damage multiplier per attack action, no gear)

| Skill | 20 | 40 | Notes |
|---|---|---|---|
| PD2 Zeal | 30.2x | 45.2x | 3 hits |
| PD2 Frenzy | 28x | 38x | dual wield |
| PD2 Sacrifice | 18.5x | 24.5x | + splash carrying skill damage |
| PD2 Fury | 13.0x | 17.8x | 3 hits |
| PD2 Double Throw | 10.7x | 13.9x | per target |
| PD2 Blade Fury | 0.75x per blade | | + flat |
| **Cleave** | 8.2x per target in a 240-degree arc | 9.2x | unchanged |
| **Mirrored Blades** | 5.45x (reading A) or 10.45x (B) | 5.8x | G3 |
| **Echoing Strike** | 2.04x by the table; up to 20x if echoes are not split | 2.94x | G1 |

Skill damage % adds to gear and mastery %, so gaps narrow with gear: at +400% weapon damage Zeal is about 42x and
Echoing Strike about 6.6x. On top of each weapon hit Hex Bane adds 1.4-1.9k magic at 20 and 5.2-6.1k at 40. A
two-hander roughly doubles base weapon damage against PD2's one-handed references.

### 7.4 Survivability

| Layer | Now, 1 point + 20 from gear | Proposed, 1 point + 20 | Proposed, 20 points | PD2 anchor |
|---|---|---|---|---|
| Blood Oath redirect | 25% | 1% | 20% | none |
| Hex Siphon, enemy damage | -33% | -11% | -30% | Weaken -29% at 20 |
| Sigil Lethargy, attack speed | -50% | -36% | -35% at 20, -45% from 30 | Decrepify -39% at 20, cap -60 |
| Psychic Ward | 245, no cooldown, 3 s stun | 245, 2 s cooldown, 1.4 s stun | 805 | Bone Armor 806, 2 s |
| Consume life | +25% | +6% | +25% | - |
| Melee intake, three multiplicative layers | 25% | 56% | 31% | Decrepify alone 61% |

After the change the full defensive package still exists, but it costs about 80 hard points, which is a build.

### 7.5 Mobility

| Skill | Cooldown at 1 / 20 / 26+ | Cost |
|---|---|---|
| Teleport (Sorceress) | none | mastery debuff 1 s, -50% at 1 to -31% at 20 |
| Dragon Flight | 2.0 / 1.24 / 1.0 s | 15 mana |
| Blood Warp | 5.8 / 2.0 / 0.8 s | 12% life |
| Blink (Enigma) | charges | - |
| **Blade Warp now** | 0.8 / 0.8 / 0.8 s | 15 mana |
| **Blade Warp proposed** | 2.0 / 1.24 / 1.0 s | 15 mana |

### 7.6 Resource sustain

Mana per cast at 20 **[C]**: Apocalypse 51, Abyss 42, Ring of Fire 17.5, Flame Wave 16.5, Echoing Strike 16.5,
Miasma Chains 14, Blood Boil 8.5; Bind Demon 26 per second while channelling. PD2: Fire Ball 9.75, Bone Spear 11.75,
Nova 17.5, Zeal 2. The fire rotation spends about 61 mana per second at 20 against about 24 for a Fire Ball Sorceress
**[E]**, on half her mana per level. Hence the `ManaPerLevel` change (3.4). Sustain tools stay: Eldritch Blast 5% mana
steal, Hex Siphon mana per kill, Ars Al'Diablolos and Hellwarden's Will mana per kill.

### 7.7 Utility

| Utility | Warlock after the change | PD2 anchor |
|---|---|---|
| Resist debuff | Apocalypse -24 at 20, -40 from 36, fire only | Lower Resist -39 at 20 (three elements), Conviction -50 |
| Slow | Lethargy zone, -35% at 20, cap -45, not a curse | Decrepify -39% at 20, cap -60, a curse |
| Crowd control | Rancor enrage 100% in a zone; Ward stun 1.4 s | Confuse; Bone Prison |
| Party buff | Tainted fire-resist aura +61% | Resist Fire aura |
| Execute | 5-13% (`calc1`) on ordinary targets, fixed 10% (`calc2`) on champions/uniques/superuniques; `boss`/`primeevil` excluded | none |

---

## 8. Original implementation roadmap

| Issue | Work package | Kind | Blocked by | Verified by |
|---|---|---|---|---|
| [#2984](https://github.com/synpoox/pd2-resurrected/issues/2984) | Static decode of D2R's Warlock skill functions (G1-G18), results in `docs/research/warlock/mechanics.md` | Disassembly, docs. No game. | none | Each answer cites the function read |
| [#2985](https://github.com/synpoox/pd2-resurrected/issues/2985) | Runtime checks for what the decode cannot settle, plus spot-checks of Echoing Strike and Bind Demon | Game checks | #2984 | One line per check |
| [#2986](https://github.com/synpoox/pd2-resurrected/issues/2986) | Defect batch (bugs [#2997](https://github.com/synpoox/pd2-resurrected/issues/2997)-[#3001](https://github.com/synpoox/pd2-resurrected/issues/3001)) and `tools/tests/test_warlock_balance.py` | Data | none | T1-T4 |
| [#2987](https://github.com/synpoox/pd2-resurrected/issues/2987) | Hard-point gates, caps, cooldowns | Data | none | T5-T7 |
| [#2988](https://github.com/synpoox/pd2-resurrected/issues/2988) | Sigil scaling and Sigil Death explosion | Data | none | T8 |
| [#2991](https://github.com/synpoox/pd2-resurrected/issues/2991) | Mana per level and item fixes (I3-I8) | Data | none | T11 |
| [#2989](https://github.com/synpoox/pd2-resurrected/issues/2989) | Proposed Hex Bane, Eldritch Blast and Hex Siphon synergy changes | Omitted by owner decision | | T9 dropped |
| [#2990](https://github.com/synpoox/pd2-resurrected/issues/2990) | Demon numbers: Goatman, Tainted, Blood Oath | Data, strings | #2984 | T10 |
| [#2992](https://github.com/synpoox/pd2-resurrected/issues/2992) | Bind Demon exclusions (event, boss and boss-fight spawns by default) | Data if possible | #2984 | Posted list, owner decision |
| [#2993](https://github.com/synpoox/pd2-resurrected/issues/2993) | Demon acceptance against the Druid summoner | Owner play session, game test | #2986, #2987, #2990, #2991, #2992 | Owner playtest |
| [#2994](https://github.com/synpoox/pd2-resurrected/issues/2994) | Eldritch acceptance against the Sacrifice Paladin | Owner play session, game test | #2984, #2985, #2986, #2987, #2991 | Owner playtest |
| [#2995](https://github.com/synpoox/pd2-resurrected/issues/2995) | Chaos acceptance against the Combustion Sorceress | Owner play session, game test | #2984, #2986, #2988, #2991 | Owner playtest |
| [#2996](https://github.com/synpoox/pd2-resurrected/issues/2996) | Close-out docs and feature-branch handover | Docs | #2993, #2994, #2995 | Review |

---

## 9. Original validation plan

Automated Warlock coverage comprises T1-T4, T10's committed-cell checks, T11 and `test_monpet.py`.
T5-T8 below describe proposed checks. T9 was dropped with #2989. T10 does not evaluate tooltip damage.
The [mechanics notes](mechanics.md#runtime-checks-2985) and [feature log](../../features/warlock.md#balance-targets)
record the runtime evidence and owner sign-off.

### 9.1 Static verification (CI `unit`, new file `tools/tests/test_warlock_balance.py`, reads the committed tables)

| Test | Asserts |
|---|---|
| T1 | Every `war` calc cell has balanced parentheses and every `skill('X'...)` and `miss('X'...)` reference resolves |
| T2 | No automagic group is shared between a grimoire row and a non-grimoire row |
| T3 | Each tooltip "casting delay" value equals the row's `localdelay` (Abyss at 50, Blade Warp, Apocalypse, Death Mark) |
| T4 | `flamewavefire` and `flamewavelingerfire` do not reference a row PD2 owns |
| T5 | Cross-skill and player-defensive calcs read `blvl`: Blood Oath redirect, Consume life, Hex Siphon damage, Bind Demon gates, Mirrored Blades count |
| T6 | Caps: redirect <= 20, Engorge life steal <= 50, Lethargy slow <= 45, Blood Oath resist bonus <= 50 at level 60 |
| T7 | `localdelay` present on Psychic Ward (50), Blade Warp, the three summons (25), Blood Boil (25) |
| T8 | Sigil Death Explosion `Param1/2` <= PD2 Corpse Explosion's; Lethargy slow <= 45 |
| T9 | No Warlock damage synergy exceeds 25% per level or three sources; each `skilldesc` synergy line names a skill the formula reads. Hex Bane and Eldritch Blast full-synergy damage at level 20 within 2% of the pre-change value |
| T10 | Tainted Fire Ball and Goatman tooltip values at 20 and 40 equal the table in section 7.1 within 2% (guards later edits) |
| T11 | Grimoire `gemsockets` <= `itemtypes.txt` `MaxSockets`; Warlock `ManaPerLevel` is 9 |

Existing gates stay green: `table-diff` (no PD2 row changes), `test_skilldesc_refs.py`, `test_string_ids.py`,
`test_skilltrees.py` (the Warlock keeps D2R's tree art), `test_mirror_base_bank.py`.

### 9.2 Mechanics questions (static decode first, then runtime)

Each question settles one **[H]**. Most can be answered without the game by reading D2R's functions in the image
(#2984): the echo and blade logic (srvdofunc 166 and its missile functions), Cleave (164), Eldritch Blast (165), Blood
Oath's redirect (aura event 35), Psychic Ward's absorb (40), Sigil Death (33, 34, srvdofunc 153), Blood Boil (160),
Consume (159), Death Mark (155), Bind Demon's bind and validation code, Apocalypse (123), the cloud and wall missile
functions, and the readers of `passive_summon_resist` and the two-hander class column. The decode reads the same 346
addresses on 93847 and 95032.

What static reading cannot settle:

- **Also out of static reach (decode X5).** srvdmg 16 (Echoing Strike's damage function), the monpet lookup and evaluation, and Bind Demon's validity test.
- **Loader-owned entry points.** srvdofunc 23 (hex cast), srvdofunc 157 (sigil placement) and srvstfunc 64 (Bind Demon
  start) jump out of the game image **[C]** toolkit `knowledge/classic-109d-engine.md`. Their on-hit and periodic
  handlers are in the image; the entry code is not. Affects parts of G5, G11, G12.
- **Behaviour over time.** Pet AI cast and attack rates in practice (part of G9), and anything that depends on monster
  movement.
- **Balance.** Kill times, survival and sustain are measurements (section 9.4).

A decode can also be misread, so the two highest-stakes answers (Echoing Strike's damage per cast, Bind Demon's valid
targets) get one runtime spot-check each (#2985). Runtime checks follow `docs/agents/game-check.md` (`cheat mspawn`,
`core-events life <pct> unit <id>`, status counters), on a pinned sha.

| # | Question | Decides |
|---|---|---|
| G1 | Echoing Strike damage to one target at Mirrored Blades 0 and 20 hard points; hits out and back; is Hex Bane's flat magic applied per echo hit; does cast rate or attack speed set its speed | Echoing Strike lever |
| G2 | Do crushing blow, open wounds, leech, PD2 splash and on-strike procs fire on echoes, mirrors and Cleave | Lever, I4 |
| G3 | Mirrored Blades: is 109% a share or a bonus; melee or missile hits | Its synergy |
| G4 | Psychic Ward: damage types absorbed; stun on bosses; per-attacker limit | Ward values |
| G5 | Hexes: debuff lands on the target; one hex at a time; stacking with a curse; who Eldritch Blast's nova hits | Hex values |
| G6 | Blade Warp range; does it work where `levels.txt` Teleport is 0 or under `disable_tele`; does `localdelay` accept the formula | #2987 |
| G7 | Two-hander plus grimoire: damage column used; what Levitate's requirement cut covers | Item lever |
| G8 | Demon pool shared at 3; Blood Oath: the even split across up to 3 demons, elemental resists bypassed, is decoded; open: does the receiving demons' damage reduction apply, is `passive_summon_resist` capped | #2990 |
| G9 | Tainted Fire Ball real damage against the tooltip (does mastery multiply); AI cast rate; Goatman attack-speed stacking | #2990 |
| G10 | Blood Boil: demons erupting per cast | Its cooldown |
| G11 | Bind Demon: stock monpet.txt has no PD2-only rows, so none bind on the current baseline; PD2-only target checks wait for the rows [#3013](https://github.com/synpoox/pd2-resurrected/issues/3013) adds. Kept stats, health cap, champion/unique gates, aura pool, Death Mark synergy size | #2992 |
| G12 | Sigils: one at a time; Lethargy on prime evils; Rancor targets, own demons | #2988 |
| G13 | Sigil Death: execute on champions, uniques, map bosses; explosion type and chaining | #2988 |
| G14 | Ring of Fire: hits per cast on a large target; hit-recovery lock | Its lever |
| G15 | Miasma: cloud stacking across casts; Chains' speed stat; Abyss tick count | Miasma lever |
| G16 | Apocalypse: debuff length; stacking with Lower Resist and Conviction; value on immunes | report (D4) |
| G17 | Flame Wave: which missile deals the burn | #2986 |
| G18 | Consume: bonus per demon type | Consume values |

### 9.3 Regression coverage

- PD2's seven classes are untouched: no shared row is edited; `table-diff` proves it.
- Shared rows that Warlock skills reference (`meteorfire`, Confuse's function, Enchant) are read, never edited.
- Loader-owned slots (srvstfunc 64, srvdofunc 23 and 157) are never hooked **[C]** toolkit
  `knowledge/classic-109d-engine.md`.
- The `psychicward` stat row is never moved (code refers to it by number) **[C]** toolkit `knowledge/tables.md`.
- Bind Demon persistence across a rejoin (release 0.2.2 behaviour) is rechecked in #2993.
- Classic and LoD banks: `mirror_base_bank.py` mirrors the table; no second edit.

### 9.4 Balance acceptance criteria

Per `warlock.md`: level 90+ in Hell, same gear tier, same place, reference build played in the port.

| Criterion | Measure | Pass |
|---|---|---|
| Clear speed | Kill time on a fixed spawned Hell pack, 3 runs each | Demon and Eldritch within 20% of the reference; Chaos at or faster than Combustion and no more than 30% faster |
| Bossing | Kill time on one map boss | Demon and Eldritch within 20%; Chaos within 40% (slower is accepted) |
| Survival | Deaths over the pack runs without potions beyond the belt | No worse than the reference |
| Investment | Hard points for the tested build | 80 or more; a one-point version of any defensive skill gives under 40% of its 20-point value (T5, T6) |
| Mobility | Blade Warp casts per 10 s at the tested level | No more than Dragon Flight at the same level |
| Sustain | Mana after 60 s of the rotation on the pack, with the listed gear | Above zero without mana potions |
| Progression | Owner play session notes at level 30, 60 and 85 for each tree | No stage where the build cannot kill at its level |

---

## 10. Owner decisions (2026-12-06)

| # | Question | Decision |
|---|---|---|
| D1 | Eldritch reference build | **Sacrifice Paladin stays.** It is Top tier in S14, so "within 20%" is a top-tier bar. |
| D2 | Chaos scope | Mechanical fixes only (sigils, defects). No fire or Miasma damage tuning unless the test fails. |
| D3 | Sigils become curses | **No.** Sigils stay separate from the curse system. |
| D4 | Engine rules for Blade Warp's teleport gate and Apocalypse's immune halving | **No.** Findings are reported, not fixed in code. |
| #2992 | Bind Demon in PD2 content | Event, boss and boss-fight spawns are excluded by default. Other exclusions to be decided after the target list is known. |
| D6 | Grimoire sockets 3 at exceptional and elite | Yes |
| D7 | Trim Ars Al'Diablolos and Horazon's Splendor | Yes |
| D8 | Engine extras | Grimoire skill-roll list later, outside this epic. Damage tally command only if kill-time tests prove too noisy. |
| D9 | Abyss cooldown | **A real 2 seconds** (`localdelay` 50). |
| D10 | Warlock mana per level 6 to 9 | Yes |

2026-12-06: proposal corrected to the static decode (#2984).

2026-12-06: Bind Demon gates, chance, health cap and Consume's demon bonus keep D2R stock monpet.txt values (#3014).

**Sources**

- Tables and code: paths as cited, at `next` `5933d22b`; D2R builds 93847 and 95032 from the toolkit's `d2r-data`.
- PD2: wiki.projectdiablo2.com (Patch:Season_13, Patch_Notes, FAQ), hiimpd2.com/solo and /boss-damage (S14).
- D2R: news.blizzard.com Reign of the Warlock 3.1.1 and 3.1.2 notes and the 3.2 PTR post; mp1st.com and
  diablobytes.com 3.2 notes; maxroll.gg Echoing Strike, Summoner, Fire and Bow Warlock guides.

**Limits of this plan**

- No in-game measurement. Echoing Strike, Mirrored Blades, Miasma stacking, Bind Demon and Blood Oath's redirect
  could each move a build by a large factor; their rows above are levers, not numbers.
- Starter-stage pet strength was not modelled (Normal and Nightmare pet rows).
- The +skills budget and the PD2 tier list are community-level evidence.
