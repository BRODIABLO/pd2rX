# PD2's remaining item rules in the port

How the port builds the PD2 item rules that have no work item yet, decided in
[#158](https://github.com/synpoox/pd2-resurrected/issues/158) (map [#143](https://github.com/synpoox/pd2-resurrected/issues/143)).
What is left is in the
[inventory](../research/items/pd2-remaining-items.md)
([#148](https://github.com/synpoox/pd2-resurrected/issues/148)). Each rule is a row in [core-rules.md](core-rules.md) and on [deviations.md](../deviations.md). The work items are placed
on [roadmap.md](../roadmap.md) by [#210](https://github.com/synpoox/pd2-resurrected/issues/210).

## Scope

In: the item-event and item-rule rows of core-rules that have no work item; the 14 PD2-only item stats that only
`ProjectDiablo.dll` reads (new rows); the item rules found only on the PD2 wiki; the deviation list's data rows whose [P3](https://github.com/synpoox/pd2-resurrected/issues/47) item is
closed.

Out:

- Skill on cast and Ormus' Robes were built in [P12](https://github.com/synpoox/pd2-resurrected/issues/108). Skill on cast moves to a companion plugin (below).
- Skill on crit and skill on pierce (`docrit`, `dopierce`) stay unreachable: no PD2 item carries them. A cast-on-crit
  modifier is new content for a patch after the launch.
- Map items and recipes belong to the map system ([map-system.md](map-system.md)); uber keys, organs and the Rathma
  tomes' source to the uber bosses ([uber-bosses.md](uber-bosses.md)); item art to [#143](https://github.com/synpoox/pd2-resurrected/issues/143)'s art plan. PvP items are cut.
- Buying back a unique charm sold by mistake needs no code ([UR11](https://github.com/synpoox/pd2-resurrected/issues/338)): a vendor destroys a sold item whose uniqueitems `carry1` is set, and PD2 empties
  `carry1` on every unique charm row (its one-unique-charm rule lives in its DLL; it keeps `carry1` only on Kadala's Heirloom, row `Nethercrow`, by a space in the text cell, and on its crafted sunder charms), so the merged Gheed's, Annihilus and Torch stay in the
  vendor's store until it refreshes, at its buy price. D2R's crafted Rupture charms keep `carry1` 1004 and still vanish. The gamble refresh button is D2R's own ([#189](https://github.com/synpoox/pd2-resurrected/issues/189)). Stash search and
  gold caps went with the stash layouts.

## Decisions

- **Parity: Exact.** One core-rules row per rule, not per stat: crit chance and multiplier are one row, deadly strike
  multiplier and maximum one, Nightmare's Feast's two stats one, enhanced damage per ethereal item and per missing life
  one. Crushing blow efficiency joins the existing crushing blow formula row (both are PD2's event 16).
- **DLL-only is checked in the work item.** [#148](https://github.com/synpoox/pd2-resurrected/issues/148) found the 14 stats DLL-only from the tables, not in Ghidra. Each work
  item starts by tracing its stats in `ProjectDiablo.dll`; a stat D2R already handles shrinks to data.
- **Companion plugins first.** RuffnecKk's suite (MIT) has a plugin for several rules. [IR1](https://github.com/synpoox/pd2-resurrected/issues/189) checks each against PD2's
  numbers and against our hooks:
  - Cast Triggers takes skill on block and skill on cast. [P12](https://github.com/synpoox/pd2-resurrected/issues/108)'s listener walk is removed once it passes; Ormus' Robes
    (func 25 -> 26) stays in core-rules. If it clashes with core-rules' hooks (`0x43acb0`, event slot 16), it is forked
    into core-rules instead.
  - Ethereal Item Rules gives set items rolling ethereal. core-rules builds PD2's magic and rare affix counts (`item/affix_counts.cpp`); it replaced the Progressive Affixes companion ([BRODIABLO/Diablo#1484](https://github.com/BRODIABLO/Diablo/issues/1484)). The Item Durability and Mass Identify companions were removed ([#1467](https://github.com/synpoox/pd2-resurrected/issues/1467)); core-rules builds PD2's ethereal durability ([#1478](https://github.com/synpoox/pd2-resurrected/issues/1478)); the Almanac stays [IR5](https://github.com/synpoox/pd2-resurrected/issues/240)'s ([#189](https://github.com/synpoox/pd2-resurrected/issues/189)).
  - A mercenary's gear comes back when another is hired through D2RLoader 1.4's `drop_mercenary_equipment_on_hire` (set in `companions/manifest.json`, [#2687](https://github.com/synpoox/pd2-resurrected/issues/2687); not yet game-checked on 1.4).
  A plugin that matches PD2 closes its row; one that only comes close makes its row approximated.
- **The dye stat** (`transform_dye`) tints the output of 35 PD2 cube rows (the Annihilus corruptions and the magic-item
  "added mod" rows). The recipes work in the port without the tint: an approximated row. How D2R Reimagined tints
  items is researched for a later patch ([#190](https://github.com/synpoox/pd2-resurrected/issues/190)).
- **Wiki-only rules** get a core-rules row with status `verify`: the open wounds rework, set
  items rolling ethereal, loot from flying monsters landing on walkable tiles, and monsters killed by Chaos Sanctuary
  seals dropping nothing. Potions going to the belt and items that can't be sold are data checks. A rule the DLL does
  not have is dropped.
- **Work items are bundled by the code they share**, not one per rule.

## Work items

| # | Work item | Plugin | Blocked by |
|---|---|---|---|
| [IR1](https://github.com/synpoox/pd2-resurrected/issues/189) | Investigation ([#189](https://github.com/synpoox/pd2-resurrected/issues/189), done): RuffnecKk's suite plugins next to core-rules on 93847, each against PD2's rule | none | none |
| [IR2](https://github.com/synpoox/pd2-resurrected/issues/237) | Companions: bundle Cast Triggers (skill on block, skill on cast; [P12](https://github.com/synpoox/pd2-resurrected/issues/108)'s listener walk removed), `drop_mercenary_equipment_on_hire` and the suite plugins that pass [IR1](https://github.com/synpoox/pd2-resurrected/issues/189), with their config. Cast Triggers is 1.2.0 from d2r-tools. The in-house port activated on loader 1.4.0-beta. Live proc checks are pending. | companions, core-rules (removal) | [IR1](https://github.com/synpoox/pd2-resurrected/issues/189) |
| [IR3](https://github.com/synpoox/pd2-resurrected/issues/238) | Combat stats: the crit rework, deadly strike multiplier and maximum, the crushing blow formula and efficiency, deep wounds and the open wounds rework, Nightmare's Feast (life-steal cap, splash per missing life), enhanced damage per ethereal item and per missing life | core-rules | none |
| [IR4](https://github.com/synpoox/pd2-resurrected/issues/239) | Curses: curse effectiveness, max curses | core-rules | none |
| [IR5](https://github.com/synpoox/pd2-resurrected/issues/240) | Item use and charges: unlimited TP and ID books (`pSpell` 13 -> 17 and 18), throwing potions with PD2's weapon spell columns, item casts (`ItemEffect`), replenish charges | core-rules | none |
| [IR6](https://github.com/synpoox/pd2-resurrected/issues/241) | Cube rules: the demonic cube reroll (op 31) and corruption in one press ([ir6-cube-rules](../research/items/ir6-cube-rules.md)). The stack split moved to [#316](https://github.com/synpoox/pd2-resurrected/issues/316) (`HOTKEY_ItemQuantity` is a display toggle), stack-counting recipes to [#315](https://github.com/synpoox/pd2-resurrected/issues/315) | core-rules | none |
| [IR7](https://github.com/synpoox/pd2-resurrected/issues/242) | Equipped items: skill while equipped and phasing (the charm "only one unique" rule, [#358](https://github.com/synpoox/pd2-resurrected/issues/358)) | core-rules | none |
| [IR8](https://github.com/synpoox/pd2-resurrected/issues/243) | Item generation and loot: the ethereal bonus (25%), weapon durability loss at half the rate, the wiki rules [IR2](https://github.com/synpoox/pd2-resurrected/issues/237) does not close (rare affix split, staffmods, loot placement, seal kills), the belt and no-sell data checks | core-rules | [IR1](https://github.com/synpoox/pd2-resurrected/issues/189) |

## Game check

Each work item's rows pass their core-rules test, on a level 90+ character in Hell.
