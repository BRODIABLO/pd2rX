# Right-click map orbs

pd2rX only: the five map orbs work on a map in the inventory without the Cube. It is the same part as
[right-click corruption](right-click-corruption.md) (core-ui `shardcorrupt`), with the same arming, host request and
guest channel. The Cube recipes keep working and stay the only source of each orb's result.

1. Right-click an orb in the inventory. It is now armed.
2. Hover a map. Its tooltip shows what the click will do, or why the orb refuses it.
3. Left-click the map. The orb is put away. Shift + left-click keeps it armed until the stack runs out, also after a
   refused item.

| Orb | Accepts | Result |
|---|---|---|
| Infused Arcane Orb (`irma`) | Normal or magic map | New magic map |
| Infused Zakarum Orb (`irra`) | Normal map | New rare map |
| Infused Angelic Orb (`urma`) | Magic map | New rare map |
| Infused Horadrim Orb (`rrra`) | Rare map | New rare map |
| Orb of Destruction (`scou`) | Magic or rare map | Normal map |

One orb and one map are used. A single map's result stays in its cell. On a stack the rest of the stack stays and the
new map goes to the first free inventory cell; with no free cell nothing is used, also when the last orb would free one.

Refused, and nothing used: corrupted and mirrored maps, maps in a locked inventory row, unique and tier 4 or higher maps
(no recipe takes them), items that are not maps, and a stack with no free cell.

## How it works

`binds/shard_corrupt.cpp` reads the compiled cubemain rows whose first input takes the map's item type and whose second
is the orb. `common/map_orb.h` picks the row by the map's quality, applies the Cube's own refusals
(`common/cube_refusals.h`) and the recipes' condition that the map is not corrupted, and writes the tooltip lines. The
host makes the new map, its orb and its map in one SDK transaction, all or nothing. A stack's free cell is checked first
with the SDK's `findPlacement`.

A TCP/IP guest sends the same request as for a shard, on core-ui's channel 5. The host checks both items again.

`core-ui status` counts the orbs used. `shard-trace on` (dev, off at start) logs each use and refusal; every log line
starts with `shard:`.

## Checks

`map_orb_check` covers the tooltip lines, the refusals and every orb on every map of the committed tables.
