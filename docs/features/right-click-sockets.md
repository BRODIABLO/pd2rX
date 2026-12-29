# Right-click Larzuk's items

pd2rX only: a Puzzlebox (`lbox`), a Puzzlepiece (`lpp`) and Larzuk's Malus (`lmal`) add sockets to an inventory item without
the Cube. It is the same part as [right-click corruption](right-click-corruption.md) (core-ui `shardcorrupt`), with the same
arming, host request and guest channel: right-click the material, hover an item, left-click it, Shift + left-click to keep
the material armed. The Cube recipes keep working and stay the only source of who is accepted and of the roll.

| Material | One-handed weapons, helms, body armor, shields, quivers | Two-handed melee weapons, bows, crossbows |
|---|---|---|
| Puzzlebox, Puzzlepiece | 1-2 sockets | 2-4 sockets |
| Larzuk's Malus | 1 socket | 1 socket |

The tooltip shows the range this item can get: a Two-Handed Sword holds 3, so it shows "Adds 2-3 sockets", and a Buckler
shows "Adds 1 socket". The item stays in its cell and keeps its bonuses, its corruption and, for a quiver or a throwing
weapon, its count. A corrupted item is accepted.

Refused, and nothing used: mirrored items, items with sockets, uniques and sets for the Puzzlepiece, items that can never
have a socket (throwing potions included) and items in a locked inventory row.

## How it works

`binds/shard_corrupt.cpp` finds the first compiled cubemain row that takes the item and the material, with the Cube's own
input test. `common/larzuk_sockets.h` applies the Cube's own refusals (`common/cube_refusals.h`), cuts the row's roll to the
item's limit and writes the tooltip lines. The limit is `GameRuleService::getMaxSockets`, then the item's inventory cells
and 6, as the game's `sock` property cuts it (read at `0x3d14e0` in the mapped D2RLoader 1.4.2 image). The tooltip's range
and the click use one function, so they cannot differ.

The host rolls, adds the sockets with the row's own `sock` mod, as the Cube does, reads them back and then takes one material.
If the count is wrong or the material cannot be taken, the SDK's `editItem` removes the sockets again. If the item does not read
back and that fails too, the material is kept and an error is logged.

`editItem` does not add them, because it follows Larzuk's quest and not the Cube: it stops at 1 socket on a set or unique
item, 2 on a rare, 3 on a crafted and 4 on a magic one, and when that is fewer than asked it reports `Unsupported` and
leaves the item with them (`0x375560` in the mapped D2RLoader 1.4.2 image).

### Unidentified items

The game sends a client neither the stats nor the sockets of an unidentified item, in single player too: only the host's side
has them. So while a material is armed, the tooltip of such an item asks the host (`common/hidden_facts.h`): on the game thread
in single player and on a host, over channel 5 for a guest. The host answers only for two items in that player's
inventory, and tells only what the armed material's refusals and odds need: sockets and mirrored for Larzuk's items; those and
corrupted for a shard; mirrored, corrupted, fortified and random event for a map orb or map material; mirrored and filled
  sockets for a craft infusion; sockets, filled sockets, mirrored and corrupted for a Demonic Cube.

- One question an item. The answer is kept until the material is put away, the item moves, is identified or is clicked. A
  serial in each question drops an answer from before a click. The host answers in the order it was asked: a question sent after
  a click is answered after that click has run, never in the place of an older question that still waits.
- Until the answer comes the tooltip adds no line, except a refusal the player's game is sure of.
- Without an answer after three tries (a host with an older pd2rX), the line is "Unidentified - the click may be refused".
- The click still goes to the host, which checks everything again.

A TCP/IP guest sends the same request as for a shard, on core-ui's channel 5. The host checks both items again.

`core-ui status` counts the items given sockets. `shard-trace on` logs each use and refusal; every log line starts with
`shard:`.

## Checks

`larzuk_sockets_check` covers the tooltip lines, the refusals, the order of the edit and the cost, a failed edit, and each material on
every base of the committed tables. `hidden_facts_check` covers when the tooltip asks, which answers it takes and its lines, and
`shard_channel_check` the question and the reply on the channel, and the order question, click, question.
