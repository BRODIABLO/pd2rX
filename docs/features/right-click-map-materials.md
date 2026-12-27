# Right-click Fortification and Catalyst Shard

pd2rX only: an Orb of Fortification (`fort`) and a Catalyst Shard (`iwss`) work on a map in the inventory without the
Cube. It is the same part as [right-click map orbs](right-click-map-orbs.md): right-click the material, hover a map,
left-click it, Shift + left-click to keep the material armed. The Cube recipes keep working and stay the only source of
each result.

| Material | Accepts | Result |
|---|---|---|
| Orb of Fortification | Tier 1 to 3 and unique maps, any quality | Fortified; players have +30% velocity |
| Catalyst Shard | Tier 1 to 3 maps, except normal ones | A random event |

Both change the map as it is, so its other bonuses stay. Corrupted maps are accepted.

One material and one map are used. A single map stays in its cell. On a stack (normal maps only, so only Fortification)
the rest stays and the fortified map goes to the first free inventory cell; with no free cell nothing is used.

Refused, and nothing used: a second Fortification or Catalyst Shard on the same map, a normal map for the shard, mirrored
maps, maps in a locked inventory row, maps no recipe takes and items that are not maps.

## How it works

`binds/shard_corrupt.cpp` reads the compiled cubemain rows that take the map and the material, as for an orb. The op 30
rows refuse normal maps for the shard. `common/map_orb.h` applies the Cube's own refusals (`common/cube_refusals.h`) and
writes the tooltip lines.

For a single map the host takes the material, adds the row's mods to the map and sends it to its player, as a shard's
bonus outcome does. For a stack it makes a new normal map of the same code and Area Level with the row's mods (and the
stack's forced event, if it has one) in one SDK transaction with one map and one material: all or nothing. A stack with
any other stat is refused, since a new map would not have it.

A TCP/IP guest sends the same request as for a shard, on core-ui's channel 5. The host checks both items again.

`core-ui status` counts them with the orbs. `shard-trace on` logs each use and refusal; every log line starts with
`shard:`.

## Checks

`map_orb_check` covers the tooltip lines, the refusals and both materials on every map of the committed tables.
