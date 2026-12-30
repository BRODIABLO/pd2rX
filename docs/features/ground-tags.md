# Ground and vendor tags (BRODIABLO/Diablo#1539)

Three tags of core-ui's `groundtags` part. The rules are `plugin/common/ground_tags/tags.h` (host check
`plugin/tests/ground_tags_check.cpp`), the game side `plugin/core-ui/ground_tags/`. The limits are Erazure's (`NOTICE.md`).

## [GRAIL]

A purple `[GRAIL]` follows the ground name of a unique or set item the Holy Grail has not recorded for this character.
The name keeps its colour. An identified item is looked up by its own record. An unidentified one is judged by its base
only: it is marked while any unique (or set item) of that base that counts for the Grail is missing, so the marker says
nothing the base does not. Secret uniques do not count there. The record is core-events' (`Pd2rXDiscoveryRevision`
and `Pd2rXReadLoadedDiscoveryHistory`); without core-events there is no marker, and none while the record is not loaded,
for example when its folder cannot be read. A character with nothing recorded has a loaded, empty record.

## Sell value

An item that sells for at least the limit gets a tag before its name: on the ground, and in the tooltip of an item the
player has (inventory, stash, Cube, equipped). The other player's items in a trade never get it, and neither do items for
sale in a shop: there `($)` is a [vendor deal](#vendor-deals).
The name keeps its colour: its quality's, or a loot filter's.

| Difficulty | Character level | From | Tag |
| --- | --- | --- | --- |
| Normal | 1-4 / 5-9 / 10-19 / 20-29 | 1,000 / 3,000 / 5,000 / 10,000 | `$Nk`, the price in thousands |
| Normal | 30-59 | 10,000 | gray `($)`, orange `$` from 20,000 |
| Normal | 60+ | 20,000 | orange `$` |
| Nightmare | under 60 | 10,000 | gray `($)`, orange `$` from 20,000 |
| Nightmare | 60+ | 20,000 | orange `$` |
| Hell | any | 25,000 | orange `$` |

- Tagged: identified magic and rare gear, rings, amulets, jewels, charms and quivers, and non-magic weapons, pelts and
  shrunken heads. Not tagged: corrupted items, runewords, other non-magic items, maps, runes, gems.
- In a tooltip the tag comes before the whole name line, a loot filter's marks included (`TagOwnedName()` in `tags.h`).
- A loot filter rule that sets a text colour paints the whole label, tags included.
- The price is what an Act V vendor pays (at most 25,000 in Normal, 30,000 in Nightmare, 35,000 in Hell), read with the
  game's own price function. No quest changes it: quest rewards lower what a vendor asks, not what he pays. A vendor of an earlier act pays less in Normal: `max buy` in `npc.txt`.

## Vendor deals

In a shop, the tooltip of a magic item worth crafting has `($)` before the item's name.

| Item | Character level | Price under | Affix level after crafting |
| --- | --- | --- | --- |
| Body armor (none with "Attacker Takes Damage") and shields | 80+ | 70,000 | 75+ |
| Barbarian, Druid, Necromancer and Sorceress items, staves, wands, scepters, greater claws, greater talons, runic talons, fascias, hand scythes and battle cestuses, clubs, cudgels, spiked clubs and barbed clubs | 50+ | 30,000 Normal, 50,000 Nightmare, 100,000 Hell | 50+ |

The price is the one the shop shows. The affix level is the `crafted:` number of the item notes, so an item no craft
recipe takes is never a deal.

## For developers

`Label()` in `tags.h` builds all extra text of a label. A new ground tag is one field of `Tags` and one line there.
Labels are drawn every frame: an item is read and priced when its label appears and again after its label was gone for a
second; while it shows, it is checked twice a second for a change of identification, flags, quality or quantity. An item in a tooltip can be corrupted, repaired
or socketed under the cursor, so it is read and priced anew twice a second. Console
`ground-tags` lists the items on the ground or hovered with price, tag and Grail state; `core-ui` shows the counters.
