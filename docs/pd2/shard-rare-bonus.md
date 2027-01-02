# The bonus of a rare made by a Worldstone Shard

Read from `ProjectDiablo.dll` (SHA-256 `e7eec2564811c7b347bc62b9d738569329c4971055b8f79ce42a9a5a250e903b`, base `0x10000000`),
pseudocode and disassembly, and from the `cubemain.txt` installed with it. Nothing was run in PD2. BRODIABLO/Diablo#2086.

## When

The Cube's transmute (`0x10366fb0`) reads the row's `ladder` column. After a row with `3`, for each item left in the cube that is
not of type `0x68`, it calls `0x10364a40` with the item and flag 0 (`0x1036727a`: `xor edx, edx`). Every "destroyed (rare)" row
of gear has `ladder` 3 and carries no mods. Before the call, a rare made from an ethereal item is made ethereal.
Map rows and the Annihilus row that makes a small charm have `ladder` 1, so they never get here.

## The rule of `0x10364a40`, flag 0

1. An item whose `corrupt` stat (360) is not 0 gets nothing.
2. It walks cubemain in file order and keeps the rows that are enabled, have op 16 or 18, `param` 361 (`corruptnum`) and a
   `value` other than 0, whose second input is the Worldstone Shard (`wss`) or no item, and whose first input fits the
   item: class, type, quality, socketed or not, ethereal or not (`0x10364840`). The item is now the rare, so the rows for
   white items do not fit, and a rare that came with sockets takes the `sock,rar` rows.
3. A kept row that outputs `usetype,rar` with no third mod sets the roll: `value + rand() % (1000 - value)`. All of these
   rows have `value` 250 for a rare, so the roll is **250 to 999**, each of the 750 as likely as the others.
4. The first kept row from there on with `roll < value` is the result. The test is strict. Rows ahead of step 3 never count.
5. Its mods go on the item in order, up to the first empty one. They include `corrupt` (the result's code) and `corruptnum`
   1001, and those are the mark that it is corrupted: there is no other one.

Flag 1 is another caller's roll (851 to 999, as `desecrate`) and has no part here.

## What that gives

| New rare | Result |
|---|---|
| no sockets, rows with `sock` (values up to 500) | sockets 250 in 750, a bonus 500 in 750 |
| came with sockets, or boots, gloves, belt, ring, amulet | always a bonus |

Example, body armor: values 370, 440 and 500 give 1, 2 and 3 sockets for 120, 70 and 60 of the 750 rolls.

Sockets rolled for an item that cannot have them: the walk has no test for it. The `sock` property (function 14, D2Common
`0x46830`) caps at the item's maximum and returns at 0. So the item keeps `corrupt` 32, gets no sockets and no other result.

PD2's wiki says such a rare "will be corrupted with either sockets or a corruption modifier". The code confirms it, with that one
exception.

## In pd2rX

PD2R ported this function as `CorruptItem` (`plugin/core-events/corruption_roll.cpp`) for its event drops, but its Cube does not
call it (`next` at `0c9b4216`). pd2rX does it for the Cube and the right click: `plugin/common/rare_bonus.h`. Its own changes to
the rows apply here too: the common rolls it removed (BRODIABLO/Diablo#2061) cannot come up, and their odds go to the others.
