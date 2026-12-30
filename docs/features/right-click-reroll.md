# Right-click Demonic Cube

pd2rX only: a Demonic Cube (`imrn`) rerolls a unique or set item in the inventory without the Cube. It is the same part as
[right-click corruption](right-click-corruption.md) (core-ui `shardcorrupt`), with the same arming, host request and guest
channel: right-click the Demonic Cube, hover an item, left-click it, Shift + left-click to keep it armed. The Cube recipe keeps
working, and both use one reroll, so they keep and reroll the same things
([what is kept](core-rules/cube-ops.md#demonic-cube-rerolls)).

Accepted: unique and set weapons, armor, amulets and rings, and unique quivers, jewels, Annihilus, Hellfire Torch and Gheed's
Fortune. The enabled op-31 cubemain rows decide.

Refused, and nothing used, in this order:

| Line | When |
|---|---|
| Needs a unique or set item | any other quality |
| This item cannot be rerolled | no row takes the type (a unique map) |
| Mirrored items cannot be changed | mirrored |
| Corrupted items cannot be rerolled | corrupted |
| No room to reroll this item | filled sockets, and no free inventory space for a second item of its size |
| Unlock this inventory row to use this | the item is in a locked inventory row |

Upgraded and socketed items:

- An upgraded unique or set item keeps its upgraded base and gets new rolls of its own bonuses.
- A set item rerolls as itself, also when other set items have the same base.
- An item keeps every socket it has, also more than its row can roll, with what is in them.

An empty throwing weapon says "Repair this item first" ([the count rule](right-click-corruption.md#stack-counts)). An item without
filled sockets needs no free space: with none, the new item waits on the ground during the reroll.

## How it works

`common/demonic_reroll.h` holds the refusals and the lines. The tooltip and the host's click use the same function; the Cube's
own refusals (`common/cube_refusals.h`) are part of it, because the reroll itself does not check for corrupted or mirrored items.

The reroll is core-rules' `RerollItem` (`plugin/core-rules/item/reroll.h`). core-rules publishes it to core-ui as the plugin
service `pd2rx.reroll.v1`. SDK handles belong to the plugin that got them, so the call passes unit ids, and core-rules finds both
items again in that player's inventory. The new item is complete, socketed items included, before the old one and one Demonic Cube
are taken in one transaction. Without the service a Demonic Cube cannot be armed.

The tooltip of an unidentified item asks the host for its sockets, what is in them, mirrored and corrupted
([right-click sockets](right-click-sockets.md#unidentified-items)). An unidentified item stays unidentified, as in the Cube.

`core-ui status` counts the items rerolled. `shard-trace on` logs each use and refusal (`shard:`), and core-rules logs what was
kept (`reroll:`).

## Checks

`demonic_reroll_check` covers the refusals, every tooltip line and the committed cubemain rows. `hidden_facts_check` covers what the
tooltip asks the host.
