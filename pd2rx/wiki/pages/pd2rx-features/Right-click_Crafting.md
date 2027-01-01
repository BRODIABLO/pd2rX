# Right-click Crafting

You can use many materials without the Cube. The Cube recipes still work too. <!-- FACTS "Right-click crafting": docs/features/right-click-*.md -->

## How to use it

1. Right-click a material in your inventory. <!-- docs/features/right-click-corruption.md -->
2. Hover the item or map. The tooltip shows what will happen, or why it is refused. <!-- same; right-click-map-orbs.md -->
3. Left-click it.

Hold Shift while you left-click to keep the material ready. This does not work for the Worldstone Shard or the Tainted Worldstone Shard. <!-- binds/shard_corrupt.cpp ~1349 keep = !IsShard(code) && Shift -->

To put a material away, right-click again, press Esc or close the inventory. <!-- right-click-corruption.md -->

It cannot be started with an item on the cursor, or with a trade or vendor window open. <!-- right-click-corruption.md -->

## What you can use

| Material | Use |
|---|---|
| Worldstone Shard | Corrupts an item. The tooltip shows the odds. |
| Tainted Worldstone Shard | Annihilus only. |
| The seven craft infusions | Craft a magic or rare item. |
| Demonic Cube | Rerolls a Unique or Set item. |
| Larzuk's Puzzlebox, Puzzlepiece and Malus | Add sockets. |
| Infused Arcane, Zakarum, Angelic and Horadrim Orbs, Orb of Destruction | Change a map. |
| Orb of Fortification, Catalyst Shard | Fortify a map or add an event. |
<!-- FACTS verdict "Materials:" row; docs right-click-{corruption,crafts,reroll,sockets,map-orbs,map-materials}.md -->

## Craft infusions

They work on magic and rare helms, body armor, shields, gloves, belts, boots, weapons, quivers, amulets and rings. The item and what is in its sockets are used. You get a new crafted item on the same base, without corruption. Jewels, charms and circlets are refused. Classic jewel, rune and gem crafts stay in the Cube. <!-- checked: docs/features/right-click-crafts.md -->

## Map orbs

| Orb | Works on | Result |
|---|---|---|
| Infused Arcane Orb | Normal or magic map | New magic map |
| Infused Zakarum Orb | Normal map | New rare map |
| Infused Angelic Orb | Magic map | New rare map |
| Infused Horadrim Orb | Rare map | New rare map |
| Orb of Destruction | Magic or rare map | Normal map |
<!-- checked: docs/features/right-click-map-orbs.md table -->

Corrupted and mirrored maps, unique maps and Tier 4 or higher maps are refused. <!-- same -->

## Fortification and Catalyst Shard

| Material | Works on | Result |
|---|---|---|
| Orb of Fortification | Tier 1 to 3 and unique maps | Fortified: players get +30% velocity |
| Catalyst Shard | Tier 1 to 3 maps, not normal ones | A random event |
<!-- checked: docs/features/right-click-map-materials.md table -->

Both keep the map's other bonuses. Corrupted maps are accepted. <!-- same -->
