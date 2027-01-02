# Right-click corruption

pd2rX only: core-ui's `shardcorrupt` part corrupts an inventory item without opening the Cube. The Cube recipes keep
working and stay the only source of the odds and the outcomes.

1. Right-click a Worldstone Shard in the inventory. It is now armed: the identify cursor sound plays, the
   mouse cursor becomes the identify cursor, and the shard's icon stands beside it until it is used or put away.
2. Hover an inventory item. Its tooltip shows what the shard can do and how likely each result is, or why it refuses.
3. Left-click the item. One shard is used, and the result stays in the item's cell.

A Tainted Worldstone Shard works the same way, on Annihilus only. The map orbs share this part:
[right-click map orbs](right-click-map-orbs.md). So do an Orb of Fortification and a Catalyst Shard:
[right-click map materials](right-click-map-materials.md). And so do Larzuk's items on any item:
[right-click sockets](right-click-sockets.md). The craft infusions too: [right-click crafts](right-click-crafts.md).
And the Demonic Cube on a unique or set item: [right-click reroll](right-click-reroll.md).

These put the shard away and use nothing:

- a second right click on it, or any other right click, with or without Shift, Ctrl or Alt;
- Esc, or closing the inventory;
- a left click on anything but an inventory item, or on an item the shard refuses.

The shard cannot be armed with an item on the cursor, or with a trade or vendor panel open.

## The cursor and the icon beside it

Every material this part arms shows its own inventory icon on a small dark plate with a gold edge. The plate is 86 pixels wide
at 4K and 29 at 720p; the icon in it is 74 and 25. It stands right of the hand, level with the click point, and left of it
where the window ends. It never covers the click point. It is for mouse and keyboard: with a controller there is no icon.

Over an inventory item, the plate moves just above or below the tooltip it would cover. If the tooltip leaves no room for it,
the icon hides until the cursor leaves the item. No SDK service tells where the game draws a tooltip, so the part works it out
from the number of lines and the item's cell. If the SDK does not offer the tooltip services, the icon still shows, but it can
cover a tooltip.

core-ui's `armedicon` part (`binds/armed_icon.cpp`) draws it with the SDK's OverlayService, after the game UI, from the item's
HD sprite, and reads the pointer from the SDK's InputService. It shows what `shardcorrupt` has armed on this player's own game,
so every case above hides it, and a TCP/IP guest sees it too. If a service or a sprite is missing, the log says so and the
right click works without the icon. `common/armed_icon.h` holds the rules, and `armed_icon_check` covers them.

core-ui's `armedcursor` part (`binds/armed_cursor.cpp`) shows the identify cursor. PluginSDK 0.6.0 has no cursor service
([Diablo#1428](https://github.com/BRODIABLO/Diablo/issues/1428)), so it finds two tables of the game's cursor code by signature:
the picture of each cursor mode (`0x22be080` in the mapped D2RLoader 1.4.2 image) and the pictures of the aiming cursors
(`0x2a88750`, entry 0 is identify). While a material is armed, the hand's four modes point at the identify picture. The
game's cursor mode does not change, so a click is a plain click and spends no scroll. There is no hook. With the game's own
software cursor the hand stays. If the tables are not found, the log says so and the icon still shows.

## What the tooltip shows

| Line | Outcome |
|---|---|
| Replaced by a random rare with sockets or a corrupted bonus | a rare of the same base with one more corruption result on it ([below](#the-bonus-of-a-new-rare)), ethereal if the old weapon or armor was; the old item and everything in its sockets are gone. An item that can never have sockets only says "a corrupted bonus" |
| Replaced by a magic item | Annihilus only: a magic small charm |
| Replaced by a unique map | tier 1 to 3 maps, 1% |
| Adds sockets | items without sockets that can have them |
| No change | instead of "Adds sockets" on white boots, gloves and belts, whose socket limit is 0: the shard is used and the item is marked corrupted, with nothing added |
| Adds a corrupted bonus | every other row |

The shard's own description has the same odds: white boots, gloves and belts turn into a random rare half the time, and nothing happens the other half.

A mirrored item, an item already corrupted, a white map, a unique map, a stack of more than one map and an item in a locked inventory row are refused. A refused item stays in its cell.

## The bonus of a new rare

A rare made by a Worldstone Shard also gets a corruption result, as in PD2 (BRODIABLO/Diablo#2086). The rule, read from PD2's
code, is in [shard-rare-bonus.md](../pd2/shard-rare-bonus.md). It is the same whatever the old item was:

- The game rolls 250 to 999 on the rows for a magic or better item, so the rare result cannot come up again.
- A rare without sockets gets sockets a third of the time (250 of 750 rolls) if its rows have them. Otherwise it gets a bonus.
- A rare that came with sockets, a belt, gloves, boots, a ring or an amulet always gets a bonus.
- If it rolls sockets its base cannot have, it gets nothing more. It is corrupted all the same.

The Cube and the right click use the same code (`common/rare_bonus.h`, `common/rare_bonus_walk.h`). It makes the rare without the
mark its row carries, then puts the bonus row's mods on. If no row matches, the rare gets the row's own mark. Maps that turn
unique and the magic small charm from Annihilus do not take part.

## Common rolls

pd2rX leaves out PD2's weakest common rolls (BRODIABLO/Diablo#2061); their odds are shared by the common rolls that stay.
The odds below are for an item that has sockets or cannot get them. An item that can still get sockets gives the common
rolls 250 of its 1,000 rolls on a weapon and 240 on body armor or a helm, shared the same way.

| Item | Removed | Each common roll |
|---|---|---|
| Weapons | lower requirements, life per kill, undead damage | 7 of them, 5.3% or 5.4% |
| Body armor | enhanced defense on its own | 7 of them, 5.1% or 5.2% |
| Helms | enhanced defense on its own, life regeneration | 6 of them, 6% |
| Gloves, boots | enhanced defense, mana regeneration | 6 of them, 6% |
| Belts, rings, amulets | energy | 7 of them, 5.1% or 5.2% |

Shields, quivers, Annihilus and maps are unchanged, and so are the brick, socket, middle and top results.
An item corrupted with a removed roll keeps its bonus, and that tooltip line stays red (a lower requirements line never was: its roll is negative). The red lines
(`core-ui/corruption_marks.cpp`) read the enabled rows and the rows cubemain.txt switches off with a written `enabled` 0;
PD2's own off rows leave that cell blank, or have no roll `value`, and mark nothing.

## How it works

`binds/shard_corrupt.cpp` walks the compiled cubemain rows that take the shard and the item, in file order, with the
input test the corruption markers use (`common/cube_input_match.h`) plus the named-unique test. `common/shard_odds.h`
turns them into the odds. The first row (op 18) rolls `corruptnum`; the outcome is the first op 16 row whose value is at
or above the roll. D2R's own matcher passes `roll <= value` (read at `0x52a275` in the mapped D2RLoader 1.4.2 image), so a
value of 250 is exactly 25%. If the rows leave a gap, or make something this part does not know, it refuses before it uses
a shard.

An ethereal weapon or armor that becomes a rare stays ethereal, as in PD2 (BRODIABLO/Diablo#2181). The table says so: right before
each `usetype,rar` row of that gear stands a copy with input `eth`, output `usetype,rar,eth` and the same value. The first row
that matches wins, so the odds do not change and a plain item takes the row it always had. The Cube reads the output's `eth`
itself; the right click reads it from the compiled row (`common/ethereal_corruption.h`) and asks the SDK for an ethereal item.

The host does the work on its game thread. A replaced item is one SDK transaction: the item and one shard for the new item,
all or nothing. A unique map is made from its own uniqueitems row, so one already found this game can still come up. Any other outcome takes the shard first, then applies the roll and the row's mods to the item and sends it
to its player.

A TCP/IP guest gets the same clicks and tooltip. The click sends the shard, the item and its cell to the host over
core-ui's channel 5. The host resolves the sender, checks both items and an empty cursor, and rolls. The guest's own
game checks its padlock before it sends: the host cannot see it, because lock sync is off on D2RLoader 1.4.2.
The tooltip of an unidentified item asks the host for what the player's game does not know of it
([right-click sockets](right-click-sockets.md#unidentified-items)), so its odds and refusals are the host's.
A repeated request finds the item corrupted or gone and uses nothing. If either side lacks the part, the channel never
connects: the guest's right click does nothing new, and the Cube still works.

### Stack counts

The host takes no click of this part (corruption, map orbs and materials, sockets, crafts, rerolls) unless the counts of the material and
of the item read back: a stack's count must be at least 1 and the same from the SDK and from the game (`sockets::ReadCount`,
`common/larzuk_sockets.h`). The tooltip asks the same function. An empty throwing weapon the material would take says
"Repair this item first" in red; a count that does not read back gets no line. A refusal for another reason keeps its own line.

`core-ui status` counts the corruptions done, replaced and refused. `shard-trace on` (dev, off at start) also logs each
roll and refusal; every log line starts with `shard:`.

## Checks

`shard_odds_check` covers the odds on the committed cubemain.txt, ethereal items included, and `shard_channel_check` covers the
guest channel. `ethereal_corruption_check` covers the row's `eth` flag. `rare_bonus_check` covers the new rare's
roll. The new rare's bonus is not checked in game yet.

Checked in single player on D2RLoader 1.4.2 (2026-12-22): replaced, sockets and bonus results, tier 1 to 3 maps, throwing
weapons, the refusals, and the saved items and shard counts after a rejoin. A corrupted Annihilus applies its new stats
without being moved.

Checked over LAN with one guest on D2RLoader 1.4.2 (2026-12-22): replaced, sockets and bonus results on caps, a tier 1 map,
both Annihilus results in a charm row, and the corrupted-item and locked-row refusals. Caps, charms and shard counts were
still there after the guest rejoined; the map was not checked after a rejoin.

Checked in single player on D2RLoader 1.4.2 (2026-12-22): the socketed items warning on two helms loaded from a save and on
a unique shield after a Demonic Cube reroll, and no warning on an empty socket.

Checked in single player on D2RLoader 1.4.2 (2026-12-23): a mirrored ring is refused and uses nothing, and a clean ring still corrupts.

`armed_icon_check` and `armed_cursor_check` cover when the icon and the identify cursor show, and where the icon stands.

Checked in single player on D2RLoader 1.4.2 at 1280x720 (2026-12-27): the icon of all 20 materials, beside tooltips and at
the right screen edge. The identify cursor and the icon go away on a second right click, Esc, a use, a refusal, and a left
click on the ground or an empty cell. The cursor was read from the game's memory, because screenshots leave it out.

Checked over LAN as a guest on D2RLoader 1.4.2 (2026-12-27): both show while a material is armed, and go away on a use, when
the inventory closes and when the host leaves.
