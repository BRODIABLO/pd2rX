# pd2rX campaign difficulty

**The first test version is in the tables. It has not been played yet.** This specification records the
decisions for the permanent pd2rX campaign and its maps. Nothing in this directory loads at runtime. The
[register](../../customizations/campaign-difficulty.toml) lists every changed cell.

The target is a challenging fresh playthrough. Ordinary enemies should close distance, commit to attacks and use
their existing abilities. Players should recognize dangerous combinations and be able to reposition. Keep the
current investment in defense, sustain, resistance and damage meaningful. Preserve the time it takes to kill an
otherwise identical monster at a given level by leaving its defensive statistics alone.

## Use this specification

| Document | What it settles |
|---|---|
| [Balance configuration](balance.md) | Difficulty triples, AI decisions, bosses and elite weights |
| [Monster registry](monsters.tsv) | One record per source ID with role, AI, routes, modes and baseline values |
| [Map monsters](map-monsters.tsv) | The same for the monster classes that only appear in maps |
| [Registry guide](registry.md) | Coverage, attribution, exceptions and the difference between a reference and a spawn |
| [Implementation plan](implementation.md) | Allowed edits, sequence, source drift and rollback |
| [Validation plan](validation.md) | Offline checks and the evidence needed from solo and TCP/IP play |

Baseline is [pd2rX 5a8105dc](https://github.com/BRODIABLO/pd2rX/tree/5a8105dc62197c749baf98e58d11ddf0ec76ff8e).
The registry is a design snapshot. Reconcile it against the working tables before any implementation.

## Player experience

| Stage | Target | Time farming previously accessible content |
|---|---|---|
| Normal | Moderate, approachable opening, pressure grows toward Act V | Minimal |
| Nightmare | Challenging, equipment upgrades matter | 20–30% of play time |
| Hell | Hard, dedicated preparation pays off | 30–40% of play time |
| Late Hell | Slightly easier than an uncomplicated Tier 1 map | A Baal clear should prepare the character to enter maps |

Balance fresh solo self-found and two fresh TCP/IP characters equally. Keep normal player-count scaling.
The farming shares describe expected behavior across runs. Never enforce them with a timer, gear check,
XP penalty or drop adjustment. A prepared player with a strong build can progress faster.

A powerful single hit from a dangerous Hell elite should generally cost a properly equipped character
**40–60% of maximum life**. Exceptional combinations can exceed that. Separate individual hits from
simultaneous missiles, curse exposure and stacked auras when evaluating deaths. Routine unavoidable
one-shots on prepared characters are a balance failure.

## Decision record

| Questions | Final decision |
|---|---|
| Q1–8 | Prioritize intelligence, aggression, elites, strength and population in that order. Original emphasis 30/25/20/15/10 is guidance only. Q5 was revised to 20–30% Nightmare and 30–40% Hell. Q8 calls for a minimal positive gap to maps. |
| Q9–15, Q54, Q56 | Use family-specific combat roles and improve existing decisions. Include Souls, Dolls, Vipers, Moon Lords, suicide minions, Oblivion Knights, Council and Scarabs. No exemption solely for danger. |
| Q16–17 | Keep the existing monster skill bonus 0/3/7. Vincent's decision of 2026-12-24 replaces the earlier Hell target of 9, which raised most monster spell damage in Hell by about 13–30%. Q17 supersedes new abilities in Q15. Preserve existing skill sets. |
| Q18–23 | Reweight five random unique modifiers. Keep every other selection rule. |
| Q24–25, Q58 | The final instruction to keep pd2rX SuperUnique modifiers supersedes both the custom plugin and fixed archetype pair proposals. Use named distance only for verified dedicated classes. |
| Q26–30 | Q30 restores existing minion, champion and unique HP bonuses. Keep Q28 difficulty damage values. Leave ordinary HP unchanged. Vincent cancelled the Q27 champion, unique and minion damage and attack rating increases on 2026-12-24. |
| Q31–35 | No physical damage increase. Vincent cancelled the role increases on 2026-12-24. Preserve all monster damage, attack rating, defense, resistances and immunities. |
| Q36–42 | Preserve area levels, population, groups, elite budgets, champion chance, resistance penalties and leech. |
| Q43–47 | Apply exact My Reimagined delays and approved detection distances to five act bosses. Preserve boss movement, ability selection, durability and direct damage. |
| Q48–53, Q55 | Shared rows and global settings apply naturally. Preserve Revive, multiplayer scaling, XP, loot and regeneration. One permanent configuration. |
| Q57–60 | Use the reviewed roster, protect superior ordinary behavior and verify indirect encounter routes. |

## Boundaries

- Map monsters get the same role targets as the campaign, so maps continue its pace (Vincent, 2026-12-24).
  Keep map bosses, Ubers and the Rathma encounter unchanged.
- Preserve existing Revive eligibility, persistence, duration, modifiers and auras. Allow all naturally
  inherited effects. Which behavior survives AI switching remains a gameplay question.
- Keep existing quest flow, summons, drop tables, loot quality and XP. Loot balance is a separate discussion.
- No new abilities, custom elite controller, difficulty toggle, presets, launcher changes or new monster IDs.
  Use existing data fields. Surface any unsupported behavior explicitly.

## Design references

My Reimagined provided the boss timing targets. Its read-only source snapshot
was ca42c8a. [BK Ascension](https://github.com/BaronBeefStick/BKDiablo-Ascension) informed movement and
modifier weighting. [Castalia's role generator](https://github.com/grant0711/d2r-castalia/blob/696b86fde69bb35f2e3595732677d29dfb6f8919/tools/mod_builder/monsters.py)
informed the family split. The agreed pd2rX numbers in this specification take precedence over donor values and later donor changes.
