# Splash Tiers

In pd2rX, melee splash grows with your character's splash tier. There are ten tiers, 0 to 9. Every character starts at tier 0: 20% damage and radius 1. <!-- FACTS 3 "Splash tiers" row 1: plugin/common/splash_ladder.h Tiers; changelog "Melee splash now grows with your splash tier" -->

Splash damage is the share of the splash hit that nearby monsters take. The monster you hit is not changed. <!-- splash_ladder.h Tier::damagePercent comment -->

| Tier | Splash damage | Base radius | Character level needed |
|---|---|---|---|
| 0 | 20% | 1 | - |
| 1 | 30% | 2 | 1 |
| 2 | 40% | 2 | 10 |
| 3 | 50% | 2 | 20 |
| 4 | 60% | 3 | 30 |
| 5 | 70% | 3 | 40 |
| 6 | 80% | 3 | 50 |
| 7 | 90% | 4 | 60 |
| 8 | 100% | 4 | 75 |
| 9 | 100% | 5 | 90 |
<!-- splash_ladder.h Tiers; FACTS 3 row 1 -->

Every 20 points of increased splash radius adds 1 to your radius. <!-- splash_ladder.h RadiusBonus; FACTS 3 row 1 -->

## Tier 1

Kill Corpsefire. Every tier 0 player in the Den of Evil moves to tier 1. <!-- FACTS 3 row 2; register splash-ladder-corpsefire (#1359); changelog "Killing Corpsefire now raises ..." -->

## Tiers 2 to 9

Transmute these items in the Horadric Cube. You go up one tier at a time, and you need the level shown above. Any type of perfect gem works. <!-- cubemain "pd2rX Splash Ladder - T2..T9" (op 32); splash_ladder.h CanUpgrade; register splash-ladder-cube why "loose perfect gems of any type" -->

| To tier | Recipe |
|---|---|
| 2 | 1 perfect gem |
| 3 | Nef rune + 1 perfect gem |
| 4 | Sol rune + 1 perfect gem |
| 5 | Hel rune + 1 magic jewel + 2 perfect gems |
| 6 | Fal rune + 2 magic jewels + 3 perfect gems |
| 7 | Pul rune + Eth rune + 3 magic jewels + 4 perfect gems |
| 8 | Mal rune + Tal rune + 4 magic jewels + 5 perfect gems |
| 9 | Ohm rune + Ral rune + 1 rare jewel + 1 magic small charm + 10 perfect gems |
<!-- cubemain.txt inputs of the eight rows (read 7c: a7c_splash.py) -->

## Summons and mercenaries

Your mercenary and your summons splash at your tier. Some summons have a smaller maximum base radius: <!-- FACTS 3 row "Summons (and mercenary)"; register summon-splash (#1935) -->
- Golems (Clay, Blood, Fire), the Grizzly and Revives: 5. <!-- splash_ladder.h LargeSummons, LargeCap -->
- Skeletons, Spirit Wolves and Dire Wolves: 3. <!-- splash_ladder.h SmallSummons, SmallCap -->

## Where to see your tier

The Advanced Stats panel and the mercenary panel show the splash tier, damage and radius. <!-- FACTS 3 last row; registers splash-ladder-panel, splash-ladder-merc-panel -->

<!-- open / left out: none. -->
