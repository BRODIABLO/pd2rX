# Soul Shard drop probability lab

[Issue #911](https://github.com/BRODIABLO/Diablo/issues/911) proves the P1 targets in
[the approved economy](https://github.com/BRODIABLO/Diablo/issues/300) under a concrete native NoDrop model.
The source snapshot is pd2rX `2afd7d0d18c0f8c99ef1506d98295b0241990194`. The lab reads committed tables and builds its
candidate treasure classes (TCs) in memory. The Soul Shard is item `sfg` (#913).

[Issue #914](https://github.com/BRODIABLO/Diablo/issues/914) implements the Hell and Hell Desecrated categories (ordinary,
champion, random unique, superunique, and the five Act bosses, each with its Desecrated rate): `soul_drops.py tables`
writes their rows into `treasureclassex.txt` (`Soul Gate <key>`, `Soul Pay <key> <n>`, `Soul Miss`), and
`plugin/core-events/ubers/soul_shard.cpp` rolls the gate once per eligible kill as the last step of the death listener
(`plugin/common/soul_shard_drop.h` holds the category order). A Desecrated Zone is D2R's Terror Zone.
[Issue #915](https://github.com/BRODIABLO/Diablo/issues/915) adds the T1-T4 native maps ([below](#native-maps-t1-t4-915)).
Uber fights and the other rows below are #916; they add categories to the same header and gate list.

## Native maps T1-T4 (#915)

A native map level is 171-223 (`native_map::IsNativeMapLevel`); its tier is `native_map::NativeMapTier(level)`, so a
multi-level map takes the tier of the level where the monster dies. Tier 5 maps and the event level 220 have no target in #300
and roll nothing. Every kill in a tier 1-4 level rolls one category (`ClassifyMap`, then the dispatcher's completion step):

| Category | Gate | Odds (P1) |
| --- | --- | ---: |
| Ordinary, and any minion | `Soul Gate MapT1` ... `MapT4` | 1 in 250,000 / 200,000 / 160,000 / 100,000 |
| Champion | `Soul Gate MapChampion` | 1 in 25,000 |
| Random unique | `Soul Gate MapUnique` | 1 in 5,000 |
| Superunique | `Soul Gate MapSuper` | 1 in 1,000 |
| Map miniboss | `Soul Gate MapMini` | 1 in 200 |
| Completion | `Soul Gate DoneT1` ... `DoneT4` | 2% / 3% / 4% / 5% |

`soul_drops.py tables` writes the rows; the elite and miniboss gates serve every tier. The miniboss is a Tier 4 entrance
boss (`willowispboss`, `RadamentBoss`, `SharpToothBoss`, the three `native_dungeon.cpp` bosses): the Zhar, Warlord, Imperial and
Ureh minibosses of the table above stand in Tier 5 maps, which have no row. A monster takes at most one category: the miniboss
class first, then the minion flag, superunique, champion, random unique, ordinary.

**One completion roll per encounter.** `Encounters` in `soul_shard_drop.h` lists, per tier 1-4 level, the monstats rows whose
death completes it: the boss `native_area.h` swaps in, or the class a preset names itself (Skovos 208, Demon Road 209). A Tier 4
map completes on its second level (`fingermageboss`, `siegebeastMapBoss`, `KanemithBoss`); its entrance boss is the miniboss.
River of Blood needs both `baalminionboss` and `griswoldmap`. The progress is a per-game counter `'NS'` + level
(`soul::Advance`): each required boss sets its bit, the last one to die takes the completion gate in place of its own category
(the 2-5% is not added to a boss's elite roll), and the consumed bit is set before the roll, so a miss, a repeat death, a second
copy from the extra-boss slot or a second map in the level never rolls it again. `test_soul_drops.py` reads every boss back from
monstats and from the swap table. The map copies of the Act bosses (`andarielMap` ... `baalcrabMap`, rows 1133-1137) share the
campaign treasure class names but are other classes: no tier 1-4 level lists them or a campaign boss, the Hell Act boss
categories match the campaign classes only, and in a map they take a map category like any monster.

**Expected shards per clear.** `soul_drops.py clears` multiplies the exact gate rates (NoDrop scaling at P1, P3, P5 and P8 included)
by the kills of one clear. The engine fills a region from MonDen, the pack counts and the level shape, so the population is an
input (`--kills`, `--champions`, `--uniques`, `--supers`; the defaults are 600, 25, 12 and 1). With those defaults one clear is
worth, at P1, 0.0268 / 0.0374 / 0.0481 / 0.0654 shards in T1 / T2 / T3 / T4, of which the completion is 0.02 / 0.03 / 0.04 / 0.05;
at P8 0.0504 / 0.0704 / 0.0906 / 0.1231. The completion is most of a clear: an ordinary kill adds 0.0004%-0.001%.

## One native roll after existing rewards

A future server-side death or encounter completion dispatcher can select exactly one shard TC for the event and call
the native executor once, with the real dying monster and resolved player killer, `force/ignoreNoDrop = 0`, the monster's
item level and a separate one-result budget. The existing map-stat drops already look up a named TC and call `TcDrop`
with the monster and killer. Horazon's map reward demonstrates a separate native one-item call. Put the shard call after
existing death rewards, including the late map, key and encounter rewards, and guard it independently of their rerolls.
The dispatcher needs the death context and encounter state even when a monster has no base TC.
[Map death drops](../../plugin/core-events/maps/native_area.cpp) · [Horazon](../../plugin/core-events/horazon.cpp) ·
[Death callback](../../plugin/core-events/key_drops.cpp)

1. A gate has `Picks=1`, `NoDrop=16`, and one payload entry of weight `16`.
2. A payload row has `Picks=1`, `NoDrop=0`, one success entry and one entry pointing to an empty TC. Success either
   selects another payload or reaches `S01`. The product of all payload selections equals twice the P1 target.
   `soul_drops.py weights` prints the exact entries in all 32 candidate graphs. Each row's weight sum is at most 1,000.
3. The empty row has `Picks=-1`, zero entries and `NoDrop=0`. Its selection spends one parent pick and yields zero items.
   A current empty row, `Map Miniboss t3`, has the same zero-entry shape, with `Picks=-4`. Legacy D2MOO registers named
   empty classes and exits a negative-pick frame when its ordered index is at or above its total. The proposed dedicated
   empty row avoids a dependence on upstream's map miniboss row. Emit child rows ahead of their parents and verify that
   the target build retains and can select the compiled empty record before using this design.
   [Current TC table](../../files/data/global/excel/treasureclassex.txt) ·
   [Legacy TC loader](https://github.com/ThePhrozenKeep/D2MOO/blob/master/source/D2Common/src/DataTbls/MonsterTbls.cpp#L1308-L1347) ·
   [Legacy executor](https://github.com/ThePhrozenKeep/D2MOO/blob/master/source/D2Game/src/ITEMS/Items.cpp#L1979-L2000)

The gate's shape is a lab parameter. It gives a modest player-count multiplier even on the rarest sources. A one-entry
`NoDrop=N−1` gate would also give 1 in N at P1, but for large N its chance grows approximately n-fold before rounding.
For bosses with six existing results, appending the shard TC to the same call clips the shard, and reserving one result
first sacrifices existing loot. A flat custom 1-in-N draw would bypass native NoDrop. The separate call avoids these
constraints and applies the same native scaling rule to each eligible kill or completion.

If the target compiler drops empty records, the same rates can be implemented by testing the payload factors first
with the existing bounded RNG, then making one native `Picks=1`, `NoDrop=16`, `S01` weight `16` call on a payload hit.
The weighted factors and the native admission multiply in either order. This fallback moves only the fixed payload
weights into the dispatcher. `key_drops.cpp` already exercises a per-death bounded RNG roll with the monster seed.

## What selects the row

Use Hell difficulty, a genuine hostile death or guarded completion, and server-owned context. Exclude allied, revived,
script-cleaned and no-treasure units using the ordinary death filters. Resolve a player or credited missile, mercenary
or summon owner. Use one category per eligible kill. A completion consumes its final kill's category. Resolve encounter
bosses before generic rank, and use the minion flag before ordinary champion, unique or superunique fallback. Associate
an eligible completion with the encounter opened in this game, not the kill callback, TC name, exact number of loot calls
or monster base ID alone. For regular minions, resolve the ordinary category in the actual location.

Native selection is a witness for the *existing* loot path. For a Hell kill the game uses `superuniques.TC(H)` for a
registered superunique, `monstats.TreasureClassChamp(H)` for a champion, `TreasureClassUnique(H)` for a random unique, and
`TreasureClass(H)` for ordinary monsters and unique minions. A desecrated row, quest substitution when applicable, and a
level upgrade inside the chosen TC group can change the effective TC. Two distinct eligibility categories can resolve to
the same current TC. [Monsters](../../files/data/global/excel/monstats.txt) ·
[Superuniques](../../files/data/global/excel/superuniques.txt) ·
[D2R death drop selection and proof scope](https://github.com/BRODIABLO/Diablo/blob/5929e12b6a724c79d6db1a1bea57779f1f69c9e1/tools/d2rai-toolkit/knowledge/items-inventory.md)

| Source | Existing route and discriminator |
| --- | --- |
| Ordinary Hell and ordinary Hell Desecrated | Read campaign location and active desecration independently of TC. `zombie1` has `Act 1 (H) H2H A` and an empty ordinary Desecrated TC. Its elite variants do have Desecrated columns. Quill rats, wraiths, casters, ranged and swarms have other roots. One separate gate gives each ordinary source its own approved rate even when its own loot uses a different NoDrop or an unchanged row. |
| Ordinary T1, T2, T3, T4 | Use the opened map and victim level, including child levels. The native map-open code stores entry level and tier. `misc.type` and `len` trace `m01`–`m32` to the level rows. `zombieSiege` uses `Map H2H t3`. H2H, Cast, Miss and Swarm groups reach `Map Good tN`. For example, T3 `m18` lists `batdemonBastion` with `Map H2H t2`, and all three T4 map entry pools include `batdemon3dungeon` with `Map H2H t3`. Campaign and map classes also share equipment and junk branches. |
| Hell and map champions and random uniques | Check flags and area. `Act 1 (H) Champ A` and `Map Champ t3` have `Picks=-2`, with an item child and a potion child. `Act 1 (H) Unique A` and `Map Unique t3` have `Picks=-3`, with one item and two potion selections. Their item child often has `NoDrop=0`. The approved elite rates are shared across map tiers and between regular and Desecrated campaign. |
| Hell and map superuniques | Check the spawned superunique identity and area before the random-unique flag. `The Countess` resolves through `Countess (H)` (or its Desecrated group), then ordered rune and item rolls. `Griswold` and the Cow King likewise have superunique rows. A named or flagged map boss may use a `monstats` root and an encounter rule instead. |
| Map miniboss | Use a designated encounter role. `ZharMiniBossBigHead`, `ZharMiniBossBaboon`, `ZharMiniBossCantor`, `WarlordMiniBossShaman`, `WarlordMiniBossDefiler`, `ImperialPalaceMiniBoss` and `CityofUrehMiniBoss` are identifiable by the swap roster. Examples reuse `Map Boss T3`. `Map Miniboss t3` is empty, so that TC name cannot provide a universal route to this category. |
| Campaign Andariel, Duriel, Mephisto, Diablo, Baal | Actual campaign boss IDs `andariel`, `duriel`, `mephisto`, `diablo`, `baalcrab` and campaign location. Read the applicable Desecrated context. Each base, quest and Desecrated chain retains its existing drop logic. Normal boss rows often make seven attempts under a six-result cap. Duriel routes via a five-pick wrapper to a seven-pick base. Desecrated Act boss groups include wrappers such as Andariel's ordered one-child roots and Baal's `Baal Item (H) Desecrated`. |
| Act boss copies in maps | `andarielMap`, `durielMap`, `mephistoMap`, `diabloMap` and `baalcrabMap` share their campaign `TreasureClass(H)` and `TreasureClassQuest(H)` names. Route by map role and completion guard. A class name, even a quest TC name, cannot discriminate the copies. |
| T1–T4 map completion | Use one successful encounter transition. `Map Boss T1`–`Map Boss T4` are five-pick roots with no NoDrop and tier-map children, yet boss identity and map tier can diverge. All three current T4 final bosses use `UberAncients` (six picks), which is also an Uber Ancient TC. A global change to that TC would leak between encounters. |
| Mini-Ubers | `uberizual`, `uberandariel` and `uberduriel` in the mini-Uber arenas 133–135, each per kill. Their `Uber Izual`/`Uber Andariel`/`Uber Duriel` roots are ordered item and potion chains. `uber_drops.cpp` gives Brain, Horn and Eye through a separate native item drop. |
| Uber Tristram completion | Arena 136 and the three Uber prime class bits. The prime rows have empty normal loot fields. `TristramDeath` sets one bit for each distinct boss, then sets the dropped guard and awards the Torch and Black Soulstone once on the last death. Reuse that transition shape. |
| Diablo Clone | `uberdiablonew` is pd2rX's endgame Diablo Clone; `UberDeathDrops` checks its class and issues Annihilus plus the tier-specific optional unique. Its base TC is empty. The distinct `diabloclone` row also has an empty base TC. An encounter identifier avoids folding its separate world-event path or map Diablo into the Uber reward. |
| Rathma | `RathmaDeath` advances Poison and Bone through arena portals. The first final clone takes stage 5→6 and buffs the survivor. The second takes 6→7 and awards Jewel Fragments, an optional Tome/unique and the exit. Use stage 6→7 once, excluding earlier forms and the first clone. |
| Lucion | Arena and class guard in `lucion.cpp`; use the genuine Lucion death transition that opens the Temple and attempts the Demonic Cube. Adds, spawners, the control unit, Temple chests and desecration actions are separate events. |

[Native map open and tier](../../plugin/core-events/maps/native_open.cpp) ·
[Native swaps and multilevel map groups](../../plugin/core-events/maps/native_area.h) ·
[Unique map deaths](../../plugin/core-events/maps/native_unique.cpp) ·
[Uber drops and organs](../../plugin/core-events/uber_drops.cpp) ·
[Tristram](../../plugin/core-events/uber_tristram.cpp) · [Rathma](../../plugin/core-events/rathma.cpp) ·
[Lucion](../../plugin/core-events/lucion.cpp)

The T4 paths are `m30` (189→190, `fingermageboss`), `m31` (194→195, `siegebeastMapBoss`), and `m32`
(206→207, `KanemithBoss`). The entry-level clear cannot substitute for each final. The T3 River of Blood has both
`baalminionboss` and `griswoldmap` on level 176. In a completion rule that requires both, record each boss's bit and roll
once on the last required death, in either order. Applying a 4% roll to each would instead yield 7.84% of clears with at
least one shard and 0.16% with two at P1. If picks were distributed across two bosses, multiplying independent miss
probabilities would calibrate the chance of *any* success, and a separate once-only award would still be needed. The
single last-event roll preserves the target, has predictable player context at that instant, and is simpler to verify.

The native map open record is distinct from a completion record. For T1–T4 implementation, use the actual preset roster
and map entry for required deaths and deduplication. Count only those required units, and set the consumed guard before
the roll, whether it hits or misses. Extra boss presets, rerolled loot, visiting a second room or reporting a duplicate
death must leave that guard consumed. Zhar, Warlord, Fallen Gardens, Imperial, Outer Void, Ureh, Djinn, and Na-Krul use
`t5m` entries (`m33`–`m40`) rather than T4. Existing unique-map stages distinguish Zhar's minibosses from Zhar's final,
Warlord from his minibosses and pillar, Imperial Kamyr from the Palace final, and Rakanoth from Iskatu. These transitions
can identify roles, but #300 gives no ordinary or completion target for T5, Herald-specific target or standalone Uber
Ancient target. Do not invent these assignments when porting the approved rows.
[Map item tiers](../../tools/tests/test_native_map_items.py) ·
[Swapped bosses](../../tools/tests/test_native_map_bosses.py) ·
[Unique map completion paths](../../plugin/core-events/maps/native_unique.cpp)

## Effective rates

For total positive entry weight `W`, base NoDrop `D`, total player setting `p`, and `a` living members of the killer's
party in the same level counting the killer, let `n = min(max(stat100, 1), a + floor((p−a)/2))`. For `n=1`, use `D`
directly. Otherwise `D' = floor(W × (D/(D+W))^n / (1 − (D/(D+W))^n))`. This floor is applied inside the gate before the
draw. Here `W=D=16`. The outputs assume solo `/players` (or one local party member and other slots outside the party),
and `stat100 ≥ 4`. P1/P3/P5/P8 use `n=1/2/3/4`, `D'=16/5/2/1`, and admit the payload with probability `16/32`, `16/21`,
`16/18`, `16/17`. A party entirely in the victim's level uses `n=1/3/5/8` with cap 8, and `D'=16/2/0/0`. Relative to
P1 those rates are `1`, `16/9`, `2`, `2`. When the monster's cap is below the computed n, use the capped column. The CLI
can calculate other caps and the all-nearby party case. These are weighted probabilities. Native bounded RNG uses
modulo or masking on a 32-bit draw, so non-power-of-two denominators can have minute discrete bias. Item placement can
spend a successful pick without creating the item when the engine cannot place it.
[Native TC algorithm](https://github.com/BRODIABLO/Diablo/blob/5929e12b6a724c79d6db1a1bea57779f1f69c9e1/tools/d2rai-toolkit/knowledge/engine-server.md#3-items-and-drops) ·
[Native player count and placement](https://github.com/BRODIABLO/Diablo/blob/5929e12b6a724c79d6db1a1bea57779f1f69c9e1/tools/d2rai-toolkit/knowledge/items-inventory.md#2-death-drop-inputs)

- **Ordinary Hell.** `zombie1` can enter `Act 1 (H) H2H A` for its existing loot. That root has one pick, `D=95` and
  `W=316+241+316+30=903`. The shard uses `16/(16+D') × 1/250 × 1/1000`. At P1 this is `1/2 × 1/250 × 1/1000 = 1/500000`.
- **Ordinary T3.** `zombieSiege` uses `Map H2H t3` with the same root weights and `Map Good t3` downstream. That child has
  a T3 tier roll, gems, jewels, runes and Worldstone Shards. The shard uses `16/(16+D') × 1/80 × 1/1000`. At P1 this is
  `1/2 × 1/80 × 1/1000 = 1/160000`. A T3 swarm already has a different `D=415`, `W=601` and nonetheless uses the same
  T3 shard gate in the lab.

| Source | P1 | P3 | P5 | P8 |
| --- | ---: | ---: | ---: | ---: |
| Ordinary Hell | 0.0002% | 0.0003047619% | 0.0003555556% | 0.0003764706% |
| Ordinary Hell Desecrated | 0.0003% | 0.0004571429% | 0.0005333333% | 0.0005647059% |
| Ordinary T1 | 0.0004% | 0.0006095238% | 0.0007111111% | 0.0007529412% |
| Ordinary T2 | 0.0005% | 0.0007619048% | 0.0008888889% | 0.0009411765% |
| Ordinary T3 | 0.000625% | 0.0009523810% | 0.0011111111% | 0.0011764706% |
| Ordinary T4 | 0.001% | 0.0015238095% | 0.0017777778% | 0.0018823529% |
| Hell champion | 0.002% | 0.0030476190% | 0.0035555556% | 0.0037647059% |
| Map champion | 0.004% | 0.0060952381% | 0.0071111111% | 0.0075294118% |
| Hell random unique | 0.01% | 0.0152380952% | 0.0177777778% | 0.0188235294% |
| Map random unique | 0.02% | 0.0304761905% | 0.0355555556% | 0.0376470588% |
| Hell superunique | 0.05% | 0.0761904762% | 0.0888888889% | 0.0941176471% |
| Map superunique | 0.1% | 0.1523809524% | 0.1777777778% | 0.1882352941% |
| Map miniboss | 0.5% | 0.7619047619% | 0.8888888889% | 0.9411764706% |
| Andariel | 0.25% | 0.3809523810% | 0.4444444444% | 0.4705882353% |
| Desecrated Andariel | 0.5% | 0.7619047619% | 0.8888888889% | 0.9411764706% |
| Duriel | 0.5% | 0.7619047619% | 0.8888888889% | 0.9411764706% |
| Desecrated Duriel | 0.75% | 1.1428571429% | 1.3333333333% | 1.4117647059% |
| Mephisto | 0.5% | 0.7619047619% | 0.8888888889% | 0.9411764706% |
| Desecrated Mephisto | 0.75% | 1.1428571429% | 1.3333333333% | 1.4117647059% |
| Diablo | 1% | 1.5238095238% | 1.7777777778% | 1.8823529412% |
| Desecrated Diablo | 1.5% | 2.2857142857% | 2.6666666667% | 2.8235294118% |
| Baal | 2% | 3.0476190476% | 3.5555555556% | 3.7647058824% |
| Desecrated Baal | 2.5% | 3.8095238095% | 4.4444444444% | 4.7058823529% |
| T1 completion | 2% | 3.0476190476% | 3.5555555556% | 3.7647058824% |
| T2 completion | 3% | 4.5714285714% | 5.3333333333% | 5.6470588235% |
| T3 completion | 4% | 6.0952380952% | 7.1111111111% | 7.5294117647% |
| T4 completion | 5% | 7.6190476190% | 8.8888888889% | 9.4117647059% |
| Mini-Uber | 2% | 3.0476190476% | 3.5555555556% | 3.7647058824% |
| Uber Tristram completion | 5% | 7.6190476190% | 8.8888888889% | 9.4117647059% |
| Diablo Clone | 10% | 15.2380952381% | 17.7777777778% | 18.8235294118% |
| Rathma | 10% | 15.2380952381% | 17.7777777778% | 18.8235294118% |
| Lucion | 10% | 15.2380952381% | 17.7777777778% | 18.8235294118% |

## Existing loot impact

For every approved category and player setting, the separate call changes existing roll odds by **0 percentage points**
and expected existing item count by **0 items per eligible event**. It adds one result with the probability above and
otherwise adds zero. The existing TC eligibility, weights, quality multipliers, per-call budget and number of calls stay
the same. Run it after existing drop computations. A native bonus call consumes draws on the dying unit's seed and a
successful item uses the game's item seed and placement, so seeded future item identities or positions can diverge.

| Existing table witness | Modeled old results per call at P1 / P3 / P5 / P8 | Effect of sharing the same cap |
| --- | --- | --- |
| Ordinary Hell H2H and T3 H2H | 0.90481 / 0.99122 / 1 / 1 | Inserting a shard into the one pick dilutes every existing P1 outcome by a relative factor `1−q`, where `q` is the target P1 shard chance. At P1, the lost existing count would be about `0.000001810` per Hell kill and `0.000005655` per T3 kill. |
| T3 swarm | 0.59154 / 0.83356 / 0.93323 / 0.97249 | Different denominator, so a weight calibrated to one H2H row fails on this table. |
| Hell champion / T3 random unique | 3 / 3 / 3 / 3 and 5 / 5 / 5 / 5 | Negative picks distribute work across ordered children and ignore `NoDrop` on the parent. The model resolves the children's own positive picks. |
| Countess | 5.98360 / 5.99976 / 6 / 6 | At P1, 98.36809% of modeled calls fill all six slots. A same-call suffix would get to try on only 1.63191% of calls, and on zero at P5/P8. Reserving its slot would lose a Countess item on 98.36809% of P1 shard hits. |
| Typical map boss `Map Boss T3` | 5 / 5 / 5 / 5 | This root has a spare slot. It shares table structure with other map roles, so a suffix on this root alone leaves gaps and can be multiplied by repeat calls. |
| Hell Andariel | 5.99998 / 6 / 6 / 6 | At P1, 99.99790% of modeled calls fill all six slots. |
| Hell Duriel, Mephisto, Diablo, Baal, T4 `UberAncients`, or Mini-Uber Izual | 6 / 6 / 6 / 6 | A same-call suffix has modeled odds zero. Giving the shard first claim costs one old result per shard hit. For T4 this would displace 0.05 old results per completion at P1 and about 0.09412 at P8. |
| Desecrated Baal | 5.46421 / 5.97792 / 6 / 6 | The modeled chance of occupying all six slots is 61.72425% at P1 and 97.91330% at P3. The pre-existing NoDrop here makes a same-call shard suffix *less* accessible as player count increases. |
| Uber Tristram, Diablo Clone, Rathma, Lucion | Scripted items, separate from their empty monster TCs | Preserve the Torch and Black Soulstone, Annihilus, Jewel Fragments and the other encounter rolls. Their script's existing output is outside the ordinary TC budget. |

The TC count model is a structural analysis of the named routes. It treats terminal and generated equipment tables as
one result when reached, and uses the given roots' flags and weights with successful item creation and placement. It
does not predict a particular unique, affix or quest-conditioned item. Native tables can upgrade by level and enable
or suppress branches by condition. Those differences do not alter the separate-call proof because the entire existing
invocation runs first. Fortification, Zhar/Djinn areas, map drop stats, Item Quantity, and eligible Uber areas can add
whole TC calls. If a shard with per-call chance `q` were embedded in them, `k` executions would yield `1−(1−q)^k` for
at least one shard and could yield multiple shards. The one-event gate stays at q with every number of existing calls.
[Item Quantity](../../plugin/core-events/quantity_drops.cpp) · [Map re-rolls](../../plugin/core-events/maps/native_area.cpp) ·
[Uber re-rolls](../../plugin/core-events/uber_deaths.cpp)

## Reproduce and qualify

From the pd2rX repository root using Python 3.12 or the project CI Python:

```powershell
python -B pd2rx/tools/soul_drops.py sources
python -B pd2rx/tools/soul_drops.py weights
python -B pd2rx/tools/soul_drops.py rates
python -B pd2rx/tools/soul_drops.py rates --nearby-party
python -B pd2rx/tools/soul_drops.py impact
python -B -m unittest discover -s pd2rx/tests -p test_soul_drops.py
```

`sources` prints current Hell selectors, actual tier/level map associations, shared monster examples and the main TC
witnesses. `impact` enumerates the capped result counts. It follows either a weighted positive pick or the next ordered
negative pick, passes the remaining capacity to children, and accumulates exact rational probabilities. The tests prove
every P1 target and higher-player multiplier, the one-result bound, a nested cap collision, and the source-table witnesses.

For implementation, resolve item identity after the separate #839/#838 decision, read back the compiled gate and each
payload and empty row, and reapply the modeled probabilities to the compiled values and the actual player/party/stat-100
inputs. A forced test gate can expose one eligible dispatch per death without relying on millions of rare kills. Exercise
both orders of a multi-boss map, all six Uber Tristram orders, re-notification after a completed encounter, both Rathma
final clone orders, a shared campaign/map boss, a unique minion, and a map with repeated existing loot calls. Verify that
each keeps its preceding loot invocations and that the successful extra call produces one `S01`. Confirm that a native
miss terminates the call without giving an item and that the compiled gate uses ordinary NoDrop at the real player
count. In the current source, the game cannot deliver this shard yet. The lab establishes the configuration and the
offline result, and live qualification remains with the implementation ticket.
