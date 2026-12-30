# Balance configuration

[Campaign decisions](README.md) · [Registry](monsters.tsv) · [Implementation](implementation.md)

All triples are **Normal / Nightmare / Hell**. The registry stores the **original** values. Use the following
targets once against the unmodified pd2rX baseline. No target raises monster damage.

## Mobile combat roles

| Role | Walk and supported run delta | AI delay in frames | Detection distance |
|---|---:|---|---|
| Swarmer | +2 | 12/9/6 | 38/42/46 |
| Basic infantry | +1 | 13/10/7 | 36/40/44 |
| Aggressive melee | +2 | 12/8/5 | 38/44/48 |
| Heavy brute | +1 | 14/11/8 | 36/40/44 |
| Physical ranged | +1 | 14/12/9 | 35/38/40 |
| Arcane caster | +1 | 15/13/10 | 35/37/40 |
| Support | +1 | 13/10/7 | 38/42/46 |

### Apply in this order

1. Resolve exact `Id`, AI, role, spawn context and `MonStatsEx`. Hold stationary and special rows. Apply the five
   act boss overrides separately. Never infer eligibility by matching a name prefix.
2. Add the delta to positive `Velocity` with walking support (`mWL`). Add it to positive `Run` only with
   `mRN` and an applicable run path. Do not invent missing modes or change skill movement: rows with
   `MonCharge` keep their `Run`, because the charge reads it as its base speed. Inspect family
   animation timing when changing `BaseId` members. Movement fields are shared across difficulties.
3. For ordinary `aidel` take the shorter positive delay per difficulty. A zero on the neutral scheduling path
   means 15 frames. Check zero or empty fields against the specific routine before using any default. Preserve
   equivalent source representations. A queued wait, attack animation or skill cooldown can still dominate.
4. For `aidist` take the larger of the effective source value and role target. Blank or zero ordinarily means 35.
   Preserve 60 on all seven Bat Demons. For verified named-only SuperUnique classes use 40/44/48 as the
   minimum instead. Shared classes keep the ordinary role rule. Act bosses use their exact values below.
5. Leave every damage field unchanged, including `A1`, `A2` and `S1` coefficients, skill, missile, elemental
   and explosion damage, and attack rating.
6. For [map monsters](map-monsters.tsv), apply the same walk and run delta and only the **Hell** delay, detection
   and attack decision targets. Maps open in Hell only.

## Attack decisions

These are target percentages at the relevant **eligible AI decision**. Keep a higher existing probability.
Use an AI-specific field only after checking its exact meaning, valid range and other consumers. The role
controls timing and movement. A family rule controls a particular decision. They are independent.

| Behavior | Target (%) | Candidate mapping or limit |
|---|---|---|
| Skeleton approach | 85/95/100 | Skeleton `aip1` outside melee |
| Skeleton attack | 90/95/100 | Skeleton `aip3` in melee, preserve attack choice |
| Zombie pursuit | 50/75/95 | Zombie `aip1` inside the `aip2` distance. Preserve hit and Burial Grounds paths |
| Goatman approach | 85/95/100 | Goatman `aip1` |
| Goatman attack | 90/95/100 | Goatman `aip3` |
| Quill Rat shooting | 55/70/85 | QuillRat `aip2` inside `aip1`, keep escape and leader orders |
| Skeleton Archer shooting | 75/85/95 | SkeletonBow `aip1` within its firing window |
| Corrupt Rogue Archer shooting | 70/85/95 | CorruptArcher `aip2` after approach and retreat checks |
| Spear Cat throw | 70/80/90 | PantherJavelin `aip2` in range |
| Blowgun Fetish shooting | 60/75/85 | Behavioral target only. FetishBlowgun `aip2` governs escape. Shooting follows range and order checks |
| Succubus ranged pressure | 60/70/80 | Behavioral target only. Succubus `aip3` gates curses and `aip2` approach. Check SK5 and `aip8` interactions per variant |

The final two targets have no established independent shooting probability, so the first version leaves them
unmet and changes no `aip` cell for those two AIs. Keep unrelated parameters intact.
Record observed behavior and any unmet targets. Never substitute a curse chance, flee chance or distance for
a shooting probability. The table above records the tuning proposals under the approved custom approach.
There is no universal `aip` multiplier.

Preserve Fallen fear, archer repositioning, Zombie pursuit triggers and heavy attack recovery. Improve existing
casting, healing and resurrection decisions only where a verified parameter allows it. Preserve summon caps,
fuses, corpse effects, skill identities and signature cooldowns. Check Imp decisions across `imp1` through
`imp4` (indices 492–495). Some routines consult the four rows together. Keep the ClawViperEx shot interval
separate from approach and attack chance. Do not raise attack distance simply because detection increased.

## Act boss overrides

Set `aidist` to **42/46/50** on these five rows. Copy the exact MR delay triples even for the one-frame
Nightmare Mephisto slowdown. Preserve all other boss fields, including `aip`, attack coefficients and skill levels.
Mephisto, Diablo and Baal choose targets with their own scans, so expect little from `aidist` on those three.

| Id | Original delay | Target delay | Walk / run retained |
|---|---|---|---|
| andariel | 15/11/9 | 12/11/6 | 8 / 8 |
| duriel | 15/15/15 | 12/11/6 | 10 / 15 |
| mephisto | 15/10/6 | 12/11/6 | 8 / 8 |
| diablo | 15/13/12 | 12/11/6 | 6 / 6 |
| baalcrab | 15/13/12 | 12/11/10 | 6 / 6 |

## Random uniques

In [monumod.txt](../../../files/data/global/excel/monumod.txt), change only `upick`, `upick (N)` and
`upick (H)` cells that differ below. The numbers are relative weights. No new eligibility or fixed modifiers.

| ID | uniquemod | Original | Target |
|---:|---|---|---|
| 5 | strong | 6/6/6 | 6/6/6 |
| 6 | fast | 6/6/6 | 6/6/6 |
| 7 | curse | 6/6/6 | 6/6/6 |
| 8 | resist | blank/6/6 | blank/6/6 |
| 9 | fire | 6/6/6 | 6/6/6 |
| 17 | lightning | 6/6/6 | 6/6/6 |
| 18 | cold | 6/6/6 | 6/6/6 |
| 25 | manahit | 6/6/6 | 6/4/3 |
| 26 | teleport | 6/6/6 | 6/4/3 |
| 27 | spectralhit | 6/6/6 | 6/4/3 |
| 28 | stoneskin | 6/6/6 | 6/6/6 |
| 29 | multishot | 6/6/6 | 6/10/15 |
| 30 | aura | 6/6/6 | 6/6/10 |

Preserve the 20% champion selection constant, champion weights, transfer rules, `fPick`, monster type
exclusions, `isMelee` and `nomultishot`. Keep SuperUnique `Mod1` through `Mod3` verbatim. Additional
random rolls can still reflect these weights.

### Elite bonuses

Leave the whole `constants` column unchanged, including the champion, unique and minion HP, damage and
attack rating bonuses. It has a separate meaning from the modifier on the same row, so changing a weight
must not touch it.

## Difficulty settings

Leave [difficultylevels.txt](../../../files/data/global/excel/difficultylevels.txt) unchanged. Keep
`MonsterSkillBonus` at 0/3/7, `UniqueDamageBonus` and `ChampionDamageBonus` at 90/75/66, `ResistPenalty`
at 0/−40/−100 and all leech settings. A higher skill bonus would raise spell damage for every Hell monster
with skills, including act bosses and dedicated endgame encounters.
