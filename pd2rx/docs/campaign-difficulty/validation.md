# Validation plan

[Decisions](README.md) · [Targets](balance.md) · [Registry](monsters.tsv)

**Status:** The first test version was checked offline: table comparison, customization register, pd2rX tests
and the d2rAI audit. It has not been played. Permanent focused tests, the walk animation check, the caster and
support review and the gameplay runs below are not required for it (decision of 2026-12-24). They remain here
as a reference for later tuning.

## Offline acceptance

1. Rebuild the roster from the [documented roots](registry.md). At the baseline require 408 distinct IDs,
   seven roles covering 390 mobile enemies, five bosses and 13 held rows. Resolve every AI and mode reference.
   Explain additions, removals, newly shared IDs and upstream changes. Count reach separately from changes.
   For map monsters require 344 more IDs, 337 of them mobile, with only walk, run and Hell cells changed.
2. Compare old and new tables by exact key and column. Expect 9 changed cells in `monumod`, none of them in
   `constants`, and none in `difficultylevels`. Recompute expected `monstats` cells from the approved baseline.
   Assert no accidental reductions to aggression, invalid percentages, changed damage fields, movement on stationary entities or
   unsupported run changes. Check exact boss triples, including Mephisto 10 → 11 in Nightmare.
3. Verify protected cells and bytes outside scope. Include every `superuniques` fixed modifier, `levels`,
   `monlvl`, group and party sizes, monster identities, HP and regeneration, AC, resists, attack rating,
   leech, XP, treasure classes, skill slots, elemental coefficients, champion chance, elite HP and damage settings.
   Compare signed numeric fields without converting blanks into zeroes.
4. Run the same pinned d2rAI audit on baseline and candidate with matching guides, vanilla data, catalogs
   and plugin inputs. Compare findings by row, column and diagnostic. Explain unsupported coverage.
5. Run the customization checker, affected tests, layout checks and scoped Git diff review. Require no new
   unresolved findings, unrelated edits or registration gaps before delivery.

### Representative assertions

| Baseline case | Required observation |
|---|---|
| `skeleton2` | Walk 4 → 5. Keep Run 4 without standard run mode. Approach 70/75/80 → 85/95/100 |
| `goatman1` | Walk 5 → 7, melee targets 90/95/100. Existing idle parameter remains a delay |
| `quillrat2` | Walk 3 → 4. Shooting 45/55/55 → 55/70/85. Keep flee behavior and independent range |
| `batdemon3` | Preserve 60/60/60 even though the role and named targets are lower |
| `cr_archer1` | Shared with Coldcrow and later areas. Apply ranged detection, keep fixed modifiers |
| `maggotegg1`, `baaltaunt` | No ordinary movement or damage edits despite positive velocity fields |
| `willowisp1`, `willowisp5` | Apply caster policy. Preserve their distinct skill references and native Multishot exclusions |
| Heavy brute | Movement, delay and detection change. Every damage field stays at baseline |

## Random selection reference model

Enumerate weighted draws without replacement. At each step multiply the path probability by the selected
weight divided by the sum of the remaining eligible weights, remove that modifier and recurse. Sum paths
containing the desired modifier or pair. Use one, two and three draws for Normal, Nightmare and Hell.
Exclude champions, fixed modifiers and preset encounters from this model.

| Eligible pool | Aura | Multiple Shots | Both |
|---|---:|---:|---:|
| Normal, all positive weights | 8.3% | 8.3% | 0% |
| Nightmare, all positive weights | 15.8% | 25.5% | 2.3% |
| Hell, all positive weights | 35.4% | 48.6% | 14.3% |
| Hell, only Multishot excluded | 41.5% | 0% | 0% |
| Original Hell, all 13 eligible | 23.1% | 23.1% | 3.8% |

These are model checks, not guaranteed encounter frequencies. For live comparisons record eligibility,
actual affix count and sample size. Separate melee, ranged and excluded classes. Investigate selection
differences before attributing them to a faulty weight.

## Optional gameplay qualification after separate authorization

Use the governed D2R game-check procedure with a reserved test slot and disposable characters. Verify the
lease, process state and fingerprints first. Compare baseline and candidate under matching equipment,
character levels, resistances, player counts and area conditions. Preserve real saves and restore the slot.

| Test | Scenarios | Record |
|---|---|---|
| Solo and TCP/IP | Fresh solo melee, ranged, caster and summoner builds. Two fresh complementary characters with identical host and client content | First engagement, attack opportunities, downtime, player deaths, host/client agreement and disconnects |
| Regular packs | Blood Moor, Stony Field, Dark Wood, narrow corridors and open areas | Detection, time to first hit, pursuit, escape, Fallen fear and animation speed |
| High pressure | Dolls, Souls, Vipers, Scarabs, Moon Lords, Council, Oblivion Knights, suicide packs | Projectile overlap, curse state, defensive response, fuse and death effects, frame time |
| Quest progression | All act bosses, seals, Ancients, five Baal waves | Signature attacks, recovery, completion flags, portals and rewards |
| Persistent Revive | Raise eligible ordinary, elite and aura-bearing corpses. Change area, save, rejoin and repeat in TCP/IP | Preserved eligibility, modifiers, aura, persistence, natural inheritance, no duplication or crashes |
| Endgame boundary | Compare late Hell against a low-modifier Tier 1 map, including a shared class and a map-only class of the same family | Slight positive difficulty gap, the same pace in both, and how map modifiers that speed monsters up stack on top |

Measure successful powerful single hits separately from volleys. Log life before and after, defenses, block,
aura and curse context. Investigate repeated unavoidable one-shots against prepared characters or consistent
misses of the 40–60% design band. Track active minutes farming previously accessible content divided by total
active play minutes per difficulty. Exclude idle time and report solo and co-op separately. Treat differences
from the 20–30% and 30–40% goals as review signals. Do not rebalance drops in this work.

Report measured, failed and untested cases separately. Block gameplay sign-off on broken quests, save or
Revive loss, desynchronization, persistent animation failures, protected-field drift or unexplained regressions.
