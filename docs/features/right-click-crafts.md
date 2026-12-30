# Right-click craft infusions

pd2rX only: the seven craft infusions (`crfh`, `crfb`, `crfc`, `crfs`, `crfv`, `crfu`, `crfp`) craft a magic or rare inventory item
without the Cube. It is the same part as [right-click corruption](right-click-corruption.md) (core-ui `shardcorrupt`), with the
same arming, host request and guest channel: right-click the infusion, hover an item, left-click it, Shift + left-click to keep
the infusion armed. The Cube recipes keep working and stay the only source of the bonuses, their ranges and the item level. The
classic jewel, rune and gem crafts stay in the Cube only.

Accepted: magic and rare helms, body armor, shields, gloves, belts, boots, weapons, quivers, amulets and rings, corrupted ones
and ones with filled sockets included.

One infusion and the item, with what is in its sockets, are used. The result is a new crafted item on the same base, in the same
cell, without corruption. An ethereal item stays ethereal, because its recipe says so.

Refused, and nothing used: other qualities, types no recipe takes (jewels and charms), circlets (the Cube refuses them in helm
crafts), mirrored items and items in a locked inventory row.

An empty throwing weapon (quantity 0) is refused too: its tooltip says "Repair this item first" in red, and a vendor's repair
fills it again. The Cube crafts it as it is ([the count rule](right-click-corruption.md#stack-counts)).

## The tooltip

| Line | Where it comes from |
|---|---|
| The guaranteed bonuses | the recipe's mods and ranges, in the game's own words (`common/bonus_text.h`) |
| Plus another bonus | a guaranteed bonus `bonus_text.h` has no words for |
| Plus random crafted bonuses | what the game rolls on any crafted item |
| New item level | the recipe's `plvl` and `ilvl`: here half the character level plus half the item's level, each cut to a whole number |
| Current bonuses are lost | in red, with ", socketed items are lost" when a socket is filled |

`bonus_text.h` learns at load what each property does from `properties.txt` and `itemstatcost.txt`, and takes the words from the
game's strings, so a changed recipe needs no code. It knows a stat's value, a whole group with one value (all attributes, all
resistances), minimum, maximum and enhanced damage, ethereal and a chance to cast. For anything else, a penalty included, it
gives no line instead of a wrong one.

## How it works

`binds/shard_corrupt.cpp` finds the infusion's cubemain rows that take the item, with the Cube's own input test, and
`common/craft_infusion.h` picks the row for the item's quality, applies the Cube's own refusals (`common/cube_refusals.h`), works out
the item level as the Cube does (`0x526b94` in the mapped D2RLoader 1.4.2 image) and writes the lines. The tooltip and the click
use the same plan.

The host makes the item in one SDK transaction: the infusion and the old item for a new crafted item with the row's mods, all or
nothing. The ethereal mod is the new item's ethereal state, with the Cube's result: the full maximum durability, and 1.5 times
the base defense when the item has Enhanced Defense. This is not proven for every item: one result without Enhanced Defense showed 6
on a base of 4, unexplained. One kind of mod does not fit there: the SDK wants a property's minimum at or below its maximum, and a chance to cast has
its chance in the minimum and its level in the maximum (5 and 4 on Hitpower). The row's own mod adds that one to the new item right
after, as the Cube does, and the host reads it back; if it is missing, an error is logged.

The tooltip of an unidentified item asks the host whether it is mirrored and whether its sockets are filled. That of a quiver asks
for its item level, which the game does not send to a client
([right-click sockets](right-click-sockets.md#unidentified-items)).

`core-ui status` counts the items crafted. `shard-trace on` logs each craft with the planned and the real item level, and each
refusal; every log line starts with `shard:`.

## Checks

`craft_infusion_check` covers the refusals, the tooltip lines, the item level and every infusion row of the committed tables. It
lists every guaranteed bonus and fails if one has no wording. `hidden_facts_check` covers what the tooltip asks the host.
