# [IR7](https://github.com/synpoox/pd2-resurrected/issues/242): skill while equipped and phasing in ProjectDiablo.dll

Work item [IR7](https://github.com/synpoox/pd2-resurrected/issues/242) ([#242](https://github.com/synpoox/pd2-resurrected/issues/242), [item-rules.md](../../features/item-rules.md)):
skill while equipped and phasing. The charm "only one unique" rule left [IR7](https://github.com/synpoox/pd2-resurrected/issues/242): a Charm Inventory companion plugin
takes it (owner, 2026-11-04). What [IR7](https://github.com/synpoox/pd2-resurrected/issues/242) found about it, for that plugin: PD2's charm check (`0x10381970`, also read by
the tooltip at `0x102b2050`) switches off every unique charm in the inventory (page 0) that shares its unique row with
another one there, so two Annihilus both stop working; nothing is refused. Findings only: no PD2 or Blizzard file
content is in this repo.

## Method

Ghidra 12.2 headless, read-only, with throwaway scripts kept outside the repo: an immediate search for the PD2 ids in
`ProjectDiablo.dll` (`item_skillonequip` 191, `phasing` 278, state `phasing` 244, Phasing SelfAura 605), the strings
`StrPhasingStatDesc` and `CharmOnlySingleUniqueDesc`, decompiles of the hits; then the D2R 93847 dump for the same
paths (stat `item_aura` 151 reads, their callers, the stat callback's switch). Ids below are PD2's; core-rules uses the
merged ids (`item_skillonequip` 375, Phasing SelfAura 674, Armageddon SelfAura 662, MonCharge 486).

## What PD2 does

- **Skill while equipped is D2's item aura on another stat.** Every `equipped-skill` skill is an aura (`aura` 1:
  Energy Shield, Chilling Armor, Quickness, Blade Shield, Armageddon, Thunder Storm and Phasing SelfAura).
  - PD2 wraps 1.13c's stat callback (`0x1036f640`): when `item_skillonequip` changes, it adds the skill to the unit
    (or removes it) and starts (or stops) the item aura the way the `item_aura` case does.
  - It wraps the item aura's tick (`0x10345cc0`, the 1.13c original at `0x10316250`): a skill with an
    `item_skillonequip` level runs at that level, not at `item_aura`'s. The tick casts nothing while the unit uses
    Charge (107) or MonCharge (415), and Armageddon SelfAura (593) only in modes 1, 2, 3, 5 and 6 (standing, walking,
    running, in town or out). Other skills fall through to 1.13c's tick.
  - The tooltip (`0x102ee7a0`) prints `StrPhasingStatDesc` ("Phasing When Equipped") for Phasing SelfAura at level 1.
- **Phasing is a collision change.** The `phasing` stat is read only by its tooltip line. When Phasing SelfAura comes
  on or off through `item_skillonequip`, PD2 calls `0x10380c50(unit, on)`:
  - on: the path's collision mask drops the unit bits (player `0x1c09` -> `0xc09`, monster `0x3c01` -> `0xc01`), and
    a second 1.13c path call gets 7 (player) or 2 (monster);
  - off: the mask goes back (a player in some state keeps `0xc09`), and a third path call gets `0x80` (player) or
    `0x100` (monster), unless the unit has state 54.
  - `0x10345ed0` wraps a 1.13c state function and calls `0x10380c50` again when state 13 or 244 turns on or off.
  The three 1.13c calls are reached through PD2's name resolver. Its version tables (`0x1049b180`, `0x1049bf70`,
  `0x1049b188`; the first entry is 1.13c's ordinal, negated) name them in PD2's own 1.13c `D2Common.dll` (sha256
  `59fa5928…`), with D2MOO's names for the bodies:
  - `#11164` stores `path+0x50`: `PATH_SetMoveTestCollisionMask`. The unit bit is `0x1000`, `COLLIDE_NO_PATH`;
  - `#10647` sets the path type and its flags (`path+0x3c`, `+0x34`): `PATH_SetType`. 7 is `PATHTYPE_STRAIGHT` and 2
    `PATHTYPE_TOWARD`, the default types D2 gives a player and a monster;
  - `#11056` takes the unit's footprint off the room, stores `path+0x4c` and stamps it again:
    `PATH_SetFootprintCollisionMask`. `0x80` is `COLLIDE_PLAYER` and `0x100` `COLLIDE_MONSTER`, the defaults.
  The two other calls only reset a path to its defaults: the phasing is the move-test mask alone.
- **The client phases too.** PD2 calls the phasing function from four places: srvdo 23 (`0x103aec60`), the server
  timed-list wrapper (`0x10345ee0`), the item stat (`0x1036f6b0`), and `0x103753e0`, its wrapper over D2Client's
  `#11093` call (`+0x2b29f`). There it sets the client unit's mask from states 13 and 244, so the client predicts the
  same path the server walks.
- **Blaze phases too (Season 14).** The wiki's Blaze entry (All Sorceress Skills, Season 14) gives Cannot be Frozen and
  Phasing while Blaze is active. Read from the same DLL with REA's Ghidra load, whose addresses are the patch table's
  (`docs/pd2/patch-table`); there the phasing function is `0x10380cc0` and the state wrapper `0x10345ee0`, the two
  functions this note calls `0x10380c50` and `0x10345ed0`:
  - srvdo 23 (Blaze, Energy Shield, the Hex skills, Phasing SelfAura and the boss Blazes) is PD2's `0x103aec60`
    (written into the srvdo table at `+0x5c` by `0x1036ba90`): 1.13c's srvdo 23, then `0x10380cc0(unit, 1)` when it
    returned non-zero and the unit has a path. It reads no state: every srvdo 23 cast turns phasing on.
  - The state wrapper is unit event 12's handler: PD2's patch record writes it over 1.13c D2Game `+0xfbba4`, entry 12
    of the unit event table at `+0xfbb74` (entry 9, `+0xfbb98`, is the item aura tick). The stock handler `+0x77820`
    tail-calls D2Common `#11093`, which ends the unit's timed lists. `0x10345ee0` reads states 13 (blaze) and 244
    (phasing) before and after it: phasing goes on if either is left, off if one was there and neither is left.
    D2Client's call to `#11093` (`+0x2b29f`) gets the same treatment (`0x103753e0`).
  - So Blaze phases from the cast until its state list runs out. An Energy Shield cast also turns phasing on, and its
    expiry (neither state) never turns it off; whether PD2 players see this was not checked. The port does not copy
    this: Energy Shield gives no phasing (decided 2026-12-09).

## In the port

D2R's stat callback (`0x46fdd0`, `(game, unit, item, stat << 32 | layer, old, new)`, r9 64-bit) switches on stats
7-209 only, so stat 375 does nothing. Its entry is D2RCore's (`jmp [rip+x]`), so core-rules wraps it through PluginSDK 0.6.0's
`stageFunctionWrap`, and the client's (`0xfd1c0`) the same way. A unit must keep the game's own callback address: until
BRODIABLO/Diablo#1828 core-rules handed each unit a wrapper at `0x2f65d0` (the stat list setup), and D2RCore 1.4.2
(`+0x67e1d0`, the plan of an automatic item pickup) accepts only `0x46fdd0` or its own two (`+0x54f320`, `+0xe7f5f0`), so
`pickUpGroundItem` returned `Unavailable` for every item that needs a new place. No D2RCore code refers to the client's
callback address.

That plan does not run the callback either: it has its own copy of the cases. Its case 204 reads the item's charges
(`+0x67ee97`) and at 0 takes the remove path (`+0x67f010`, `+0x67f1c8`, `+0x679f70`, `+0x67a0c0`), so an SDK pickup took a
0-charge skill off the server's list until the next charge ran the callback's add. core-rules listens for the finished pickup
(`registerItemChangeListener`, `PickedUp`, host) and lists the worn items' 0-charge skills again.

The same path takes the skill off the server's hand, and the client keeps showing it selected. core-rules takes the
item skill from the SDK's active-skill notice of that clear (`ItemRemoved`) and, at the next game update after the pickup, calls
`setActiveSkill` when that hand is still empty. Nothing is remembered past that update, so a hand emptied at another time or by
another plugin stays as it is. A choice by the player ends the memory too, and so do putting the item on, taking it off and
leaving the game. Attack chosen on a hand that already holds it sends no notice, so the host also watches the client's select
command (0x3C).

Only two callers reach that plan in D2RCore 1.4.2: `+0x656e2d` (in `+0x656d10`) and `+0x6ac45d` (in `+0x6abfd0`). Both work on the
planned copy of the player, whose constructor (`+0x69d270`) only `pickUpGroundItem` (`+0x612700`) and
`executeExistingItemTransaction` (`+0x608120`) reach. `createItem` (`+0x604370`) and `withdrawAdvancedStashItem` (`+0x618310`) do
not (read in the captured `D2RCore.dll`, BRODIABLO/Diablo#1942).

The wrapper:

- the wrapper passes stat 375 to D2R's callback as `item_aura` (151) with the same layer: D2R's `item_aura` case
  (`0x470470`) starts or stops the item aura (`0x581970` / `0x581ae0`), unit event 9;
- the event's tick (`0x437230`) reads `item_aura`'s level. core-rules hooks it: a skill with no `item_aura` level and
  an `item_skillonequip` level gets the tick's body at that level (the cast through the server dispatcher with unit
  flag `0x20000000` and the state key, the re-add perdelay frames on), with PD2's two cast gates. Without a level the
  tick is D2R's, which removes the event;
- Phasing SelfAura: on the stat's change (the callback's new value) and on each tick, the unit's path collision mask
  loses (or gets back) `0x1000` on a player, `0x3000` on a monster.

- the skill list: the wrapper also passes stat 375 to the `item_nonclassskill` (97) case, same layer, before the
  `item_aura` case ([#3069](https://github.com/synpoox/pd2-resurrected/issues/3069)). PD2's add is 1.13c's
  `item_nonclassskill` sequence (through its version table: `#10708` no owner -1 entry, `#10008` add, `#10302` base
  level 0, the player's skill packet, `#10056`). On loader 1.4.0 the stat callback's entry (`0x46fdd0`) jumps to
  D2RCore (`+0xa2b760`), whose own stat cases (`+0x4ad6c0`, `src/game/reimpl/stats/stat_change_runtime.cpp`) run, not
  D2R.exe's body; its 97/107 case adds the same way: no owner -1 entry -> add, base level 0 (file line `0x2f`), the
  skill packet for a player, then the refresh. D2R.exe's own case (`0x4701e2`) is the same sequence. Blade Shield SelfAura's srvdo 54 (`0x56f610`) and Thunder Storm SelfAura's
  srvdo 29 (`0x554e3b`) look the skill up (`0x33dd40`) and cast nothing without it; srvdo 18, 23 and 124 do not.
  srvst 28's PD2 gate is on the manual cast path only: the tick's dispatcher (`0x43acb0`) runs srvdo alone.
- removal, D2RCore's case: when the stat falls below 1 it takes the entry's base level, clamped to 0 and to a value
  from a runtime-bound engine call `f(dataFlag, 0)` that was not identified. At 0 it clears the selected skill and sets
  the base level to 0 (no remove flag), so the entry stays; above 0 the entry stays and the selection is cleared only
  when its level with bonuses is 0. Stat 375's skills are SelfAura skills no class or monster has points in, so their
  entry ends at base level 0 either way; a class skill (Blade Shield 277) is another skill id and is not touched.
  Read from the D2RCore 1.4.0 binary (sha256 `ee2ad5b7...`, the matching Ghidra project) and the 1.4.0 game dump
  (stamp `0x69a774a9`), not run.

Blaze's phasing: D2R's srvdo slot 23 is a D2RLoader thunk and its timed lists end in D2RCore, so core-rules wraps the
slot (the table entry, as other srvdo rules do) and watches the unit in place of the expiry wrapper:

- after a cast that returned non-zero and left the unit in state 13, the mask loses the unit bits and a watch is queued
  on the game thread (`runOnGameThread`, keyed by game id, unit type and id like the ethereal recount);
- each game update the watch sets the mask from state 13 or Phasing SelfAura's `item_skillonequip` level and queues
  itself again while state 13 holds; once the state is gone it gives the bits back (unless the item still phases)
  and stops. A watch the session dropped with its game is replaced by the next cast;
- Spectral Plate's own off (unequip, the tick with no level) leaves phasing on while state 13 holds; PD2's turns it
  off until Blaze is cast again;
- the client's own player: once per frame (the SDK's frame callback, UI thread) its mask follows states 13 (`blaze`)
  and 290 (`phasing`, PD2 244), as PD2's `0x103753e0` does. Without it the server mask alone left the player blocked on
  screen in 2 of 3 walks into a frozen pack (slot check, 2026-12-09).

Left approximated, on the [deviation list](../../deviations.md): PD2's two other path calls (default resets), its state 13/244 refresh on other players' client units,
the skill-list removal (D2RCore's case leaves the entry at base level 0; PD2 removes it), and the Phasing tooltip line.

## The loader 1.4.0 crash ([#3069](https://github.com/synpoox/pd2-resurrected/issues/3069))

Innocence on a mercenary faulted at game load on D2R 3.4.0 / loader 1.4.0-beta (Slot3, 2026-12-07; core-rules 0.4.1,
sha256 `9b0137c8…`). core-rules `+0x2325d` is the return from `EquipAuraTick`'s `call r13`, `r13 = imageBase +
0x3e2b652`: `rva::SetUnitStateKey`, the 93847 address of the state key setter, a `jmp [rip+x]` thunk in D2R's `.maho`
section that leads into D2RCore. The crashing process held pointer data there (the report's bytes), so the call ran
into data. `.maho` is laid out per loader build: 0x2a00 bytes on 93847 (loader 1.3.1, stamp `0x6ab3782c`: the thunk is at that
RVA), 0x3a00 on loader 1.4.0 (stamp `0x69a774a9`), where D2R's own call to the setter (`0x1b824d`) goes to `0x3e2c034`
and `0x3e2b652` holds D2RCore slot pointers. Every
`item_skillonequip` item faults at its first tick, on any wearer; Fortitude has none, so it loaded. The tick and the
uber immolation hit (shit 64) now take the setter from `d2r::sig::SetUnitStateKey`, which follows D2R's own call to
it (Thorns already did); the equip rule stays off if it does not resolve. `tools/tests/test_loader_thunk_rvas.py`
keeps every `.maho` entry (`SetUnitStateKey`, `EventDispatchSlot`, `DamageTypeStepSlot`, `CrushingBlowApplySlot`)
signature-only. Nothing in the save is involved: the fault is in the aura tick the equipped item starts.

## Game check

`tests/game/core_rules_checks.py`, tag `core-rules-ir7`: `skill-on-equip` (Blackoak Shield's Chilling Armor SelfAura
starts at 11 on equip, ticks with state chillingarmor, stops on unequip) and `phasing` (Spectral Plate: the player's mask
`0x1c09` -> `0xc09`, back on unequip). Blaze's phasing, slot check on D2R 3.4 / loader 1.4.1 (2026-12-09, level 99 Sorceress, Blaze 20, `cheat monfreeze 1`):
without Blaze the player stops at a column of frozen zombies (3 of 3); with Blaze active she walks straight through
it (3 of 3), and is blocked again once it ends. The `core-rules` counter reads `phasing 10 (blaze casts 3, client 5)`.
Before the client player was phased, she was blocked in 2 of 3 walks with Blaze active.
TCP/IP pair on the same build (host Amazon, joiner Sorceress with Blaze 10, 25 frozen zombies around both): with Blaze
the joiner walks straight through the zombies 3 of 3 (the fire trail crosses them), and the host's screen shows the
same path, with no snap-back. Counters: host `phasing 6 (blaze casts 3, client 0)`, joiner `phasing 6 (blaze
casts 0, client 6)`. The host's client never changes the joiner's mask: other players are drawn at the server's
positions, so phasing the local player is enough.
