# Inventory hotkeys

core-ui's `hotkeys` part gives the inventory, stash and Cube PD2's mouse binds (#1567), with pd2rX's identify on Ctrl + right click.
The table describes local play. Guest shortcuts are covered below.

| Action | Default | What it does |
|---|---|---|
| `drop` | off | Drops the item at your feet, with the stash, Cube, trade or any other panel open |
| `stash` | Shift + right click | Moves the item to the stash, or back to the inventory; only with the stash panel open, on either button (with it shut the click stays D2R's, #2619). A Gems, Materials or Runes tab item goes to its tab cell and a map of the base the Maps tab shows goes onto the Maps tab, as Ctrl + click puts them (#1773, #1774) |
| `cube` | Ctrl + Shift + left click | Moves the item to the Cube (back from the Cube), even with the Cube closed and any other panel open. A stash stack past its max stack (50; stash tabs hold 255) sends 50 and the rest stays home (#2899): one SDK transaction when the SDK reads the count, else (map currency, boss parts: #1628) 50 made in the Cube and the source cut natively, each read back and undone on failure |
| `identify` | Ctrl + right click | Identifies the item with a Horadric Almanac, a Scroll of Identify or a Tome of Identify, see [Identify](#identify-pd2rx-brodiablodiablo1564) |

A full destination leaves the item in place. Stash moves require an open stash panel.
Local moves play the item drop sound; D2R plays it for an item that lands on the ground. Local identification plays the identify cursor sound.
The sections below describe which shortcuts
TCP/IP guests can use with the default bindings (#2130).

Two more clicks are fixed, see [Cube and upgrade clicks](#cube-and-upgrade-clicks-pd2rx-brodiablodiablo2055):

| Click | On | What it does |
|---|---|---|
| Shift + right click | The Horadric Cube | Empties it into the backpack |
| Shift + right click | A Gems, Materials or Runes tab stack that has a Cube upgrade | Makes one upgrade |

Without a Horadric Cube in the backpack or personal stash, `cube` sends nothing into the Cube: the item stays
where it is (BRODIABLO/Diablo#1792). The Cube grid is the player's own, so any Cube picked up later shows what it holds.

## Stack split

core-ui's `split` part: with a stack held, Ctrl + left click puts one item down and keeps the rest on the cursor (#316,
[stack-split](../research/items/stack-split.md)). As in PD2, tomes, throwables (throwing knives, axes, javelins and
potions) and ammo (arrows, bolts) never split (#1789): the stack goes down whole, and the log reads `split: refused`.
PD2 prices a throwing weapon as one item whatever its stack size, buying and selling (#1539,
[item-prices](../research/items/item-prices.md)), so a split would turn one bought stack into many full-price sales.
On a Shared stash tab (#1820) the SDK reads the stack's count as 0 and refuses `splitStack`, so the split goes through the
inventory: the stack moves there, splits, and the item left down moves back to its page and cell. With no free inventory
cell the stack stays down whole and the log reads `split: refused, no room in the inventory`.
The move back home took over the client's cursor, so the rest was held but not drawn until the next click put it down
([#2097](https://github.com/synpoox/pd2-resurrected/issues/2097)). After that move an `editItem` of the cursor stack to its
own count sends it again, as `ResendCursor` does for the stash ([stash-affinity](stash-affinity.md)); the `split:` line ends
with `(resent 0)` after a shared-page split, `(resent 2)` elsewhere.

## Identify (pd2rX, BRODIABLO/Diablo#1564)

Ctrl + right click identifies an unidentified item in the backpack, Cube, stash or a custom page. It uses the first of these:

1. a Horadric Almanac in the inventory: free, and it also identifies the rest of the inventory and Cube
2. a Scroll of Identify in the inventory
3. a Scroll of Identify in the belt
4. a Tome of Identify in the inventory with a charge left; the last one leaves an empty tome

With none of them, and on an identified item, the click does nothing. It never drops the item.

The host spends the source first, then calls D2R's own identify (`common/native_identify.h`): `editItem` leaves the item out of
the Chronicle and sends no notice (D2RLoader/D2RLoader#264). A source that cannot be spent identifies nothing, and an identify that
changes nothing gives the scroll or charge back. A destroy pays for a scroll. `destroyItem` refuses a belt item, so a belt scroll
goes to the empty cursor in the same step and is destroyed there; with an item on the cursor the click does nothing. The tome's
last charge is a stat write of 0, then a move onto its own cell so that the client draws it. A guest sends the item's id over the `transfer`
channel; the host takes the target and the source from that player's own items.

D2R's identify sends each client an item update (`0x9d` action `0x14`) that names the unit whose inventory holds the item, and the
client takes the item out of that unit's inventory. A shared stash page is the inventory of its own proxy unit, not of the player, so
the call names the page's unit there (`ItemInfo::owner`). With the player the client asserts at `Item.cpp:3052`, on a host too.

An item it can identify now shows a yellow "Ctrl + Right Click to Identify" above D2R's own shortcut lines. D2R's
"Ctrl + Right Click to Drop" is taken out on these grids.

## Cube and upgrade clicks (pd2rX, BRODIABLO/Diablo#2055)

Each click has a yellow tooltip line, shown only when the click would change something. Mouse and keyboard only.

**Send to the Cube.** The `cube` bind, Ctrl + Shift + left click by default. Its line names the player's own bind. It is hidden
with no Cube, with a full one, and on a charm behind the padlock. With Merc Belt loaded and
the default bind, the potions the mercenary's belt takes are left to Merc Belt and have no Cube line; a potion in the Cube comes out.
D2R writes its own "to Move to Cube" line by rules of its own: with a Gems, Materials or Runes tab open, not with the Cube open. So
the footer's text decides, not the open panel: an edit of the whole footer (`KeepOne` in `binds/cube_clicks.cpp`) finds D2R's line by its string
`InventoryItemTooltipAppenderMoveCube` and takes it out beside ours. It goes too where Ctrl + Shift + left click is ours or Merc Belt's and
does not move the item. With another bind, or the bind off, it stays where ours is not shown, because that click is D2R's then.

The left click goes through the input listener, as the right ones, so a cell behind the stash search list is covered.

**Empty the Cube.** On a Cube in the backpack or personal stash, with the stash open or shut. Each item is one transaction to an
automatic backpack cell, so what does not fit stays inside. An empty Cube has no line. Ctrl + left click still moves the Cube itself.

**Upgrade a stack** (`binds/stash_upgrade.cpp`). "Shift + Right Click to Upgrade (3 Tal - 1 Ral)". The costs are the loaded cube table's:
an enabled recipe for everybody, with one ingredient of 2 or more of an item code and one plain output by code, both runes, both gems or
skulls, or both rejuvenation potions. Recipes with a gem or key next to the stack are never used. The committed table gives 61 upgrades
(runes El to Lem 3, Pul to Cham 2, gems and skulls 3, small rejuvenation potions 3); `stash_upgrade_check` lists them.
The gem type is asked as `"gem "`, with a blank: `isItemClassOfType` and `isItemOfType` of D2RLoader 1.4.2 compare the four bytes
with the loaded ItemTypes row as they are, and that row is filled with blanks. The SDK header names zero bytes, which match no row.

- One click is one transaction on the host: both counts change or neither. It has two `AdvancedStashChange` operations.
- Too few items, a full target cell or a remove-only tab: no line, and the click does nothing.
- A target that was never stored has no entry in the tab (the SDK answers `Unavailable`), and the loader (1.4.2) refuses to add to its
  count. The host then makes one target item in the backpack, or in the player's Cube when the backpack is full. The same transaction
  that takes the cost puts that item in the tab (`Place`), which makes the entry. If the transaction is refused, the item is
  destroyed; if that fails too, the upgrade stays off until the next start. Without a free cell there is no line, and the click does nothing.
- The plugin reads both counts again after the click. If they do not match the answer it logs a warning and stays off until the next start.
- Stacks without an upgrade (the top of a chain, materials) keep the old Shift + right click, which takes up to 50 out. Ctrl + left
  click takes out every stack.

A guest's three clicks are requests to the host, which reads the Cube, the recipe and the counts itself. The upgrade request carries only the
item class. Host and guest need the same pd2rX version.

Offline: `cube_clicks_check`, `stash_upgrade_check`, `item_moves_check` and `guest_transfer_check`.

## Rebinding

`<game>\mods\<mod>\d2rloader\config\core-ui-hotkeys.toml` is written on first run. Each line is `action = "modifiers+button"`
(modifiers `shift`, `ctrl`, `alt`; button `left` or `right`; `off` turns an action off). Restart the game after a change.
`drop` is off, or `ctrl+right` with `identify` on another click. The identify line in the tooltip names its bind; D2R's own
lines name the default binds only. A file without the line `# pd2rX layout 3` is moved once: `cube = "ctrl+shift+right"` becomes
`ctrl+shift+left`, unless `stash` or `identify` already has that click (the log then says so). A file without `# pd2rX layout 2` or 3 also has
`drop = "ctrl+right"` turned off and `identify = "shift+left"` moved to `ctrl+right`. Every other line stays. There is no Options > Controls
entry: the SDK input service binds keys, not mouse chords.

## Ordinary TCP/IP stash moves (#2130)

Guests can Shift + right click an ordinary backpack item to send it to the selected personal or shared stash tab.
The same click on a stored item sends it back to the backpack. Open both panels and leave the cursor empty.
The inventory padlock still protects charms in the lower rows. Reserved items and pages keep their own routing.

A guest has no authoritative SDK game thread, so the move is an SDK request (`requestItemMove`, #1423). The client checks
the destination first and sends nothing when it is full. The request itself runs through the cursor in two commands.

| Result | Where the item is | What the plugin does |
|---|---|---|
| Applied | anywhere | Nothing more |
| Refused | old cell, destination or not found | Nothing more. A drop that worked can be reported as Refused |
| Refused | cursor | Asks once for the item's old cell |
| TimedOut or Cancelled | anywhere | Nothing: the host may still apply the move, and a second request could lose or double the item |

One request is open at a time. A click during it does nothing.

For a LAN check, move one ordinary item both ways on each tab and rejoin to verify one copy.
Repeat with a full destination and a locked charm in the lower rows. Both should leave the item in place.

## How

Left clicks arrive as the SDK's item interaction event, except the `cube` bind. D2R sends none for a right click or for a click on a Gems, Materials
or Runes cell, so one SDK input listener (`binds/item_moves.cpp`, stage First) sees those before D2R acts (#1423). `getUiFocus`
names the item under the mouse or the pad's focus. A tab cell has no item handle: its widget name ends in the item code.
A click that is not a bind stays D2R's.

Local moves and drops are SDK item transactions (`executeExistingItemTransaction`) on the game thread. A drop is one
`Place` to the ground. A Gems, Materials or Runes deposit is one transaction: a `Place` to the Advanced Stash, which counts any stack as
one item, and an `AdvancedStashChange` that adds the rest of the stack's count. A refusal moves nothing.
When the tab has less room than the stack, it takes what fits and the rest stays in its cell.
A local take from those tabs is one new stack of up to 50 (`withdrawAdvancedStashItem`), which then fills the carried stacks of
that item. Potions, tokens and shards make no stack, so they come out one at a time until one does not fit.
With the padlock on, a drop from rows 5-8 is refused for charms only.

Sounds play through the SDK. An item's drop sound id has no public source in SDK 0.6.0, so D2R's own lookup finds it.
`core-ui` logs up to 60 `item move:` lines per game process, each with the item, the destination and the result.
The `core-ui` console command also prints how many item sounds the plugin has played.

## Guest Cube moves and reserved deposits (#2130)

Ctrl + Shift + left click moves an item between the backpack and the Cube of a player who owns one (#1792). The host resolves the sender on the game thread, checks the source cell, quantity, empty cursor and backpack lock, then runs the same Cube move or capped split. The guest plays the item's drop sound once the request is sent;
the host can still refuse it (a full Cube, a changed item), so check the Cube. Shift + right click on an eligible backpack item with Maps or Bossing open uses the same deposit request as Ctrl + click (#3322). Native drop and stock tab deposits keep their original paths.

On Personal or ordinary Shared pages, guests can Ctrl + Shift + left click any occupied cell of
nonstacking armor, weapons, rings, amulets, jewels and charms. Quest items and containers are excluded.
Own a Cube (backpack or personal stash), empty the cursor and leave room in it. Keep the stash open.
Plain stacks (keys, tomes, arrows, throwing weapons) of up to 50 on Personal move
whole. A larger stack, a stock-tab stackable (runes, gems) or a Shared-page stack (its count reads 0, #1820) stays put.
The item goes straight to the Cube by one request (#1423), with the results of the table above.
Reserved pages and stock stack tabs are outside this shortcut.

The plugin build reads item dimensions and stack flags from armor, weapons and misc tables. The host checks
a charm's last occupied backpack row against the padlock, so one that crosses into the charm rows stays too.

LB + RB + A on a stash stack of up to 50 makes the same request. A larger stack, or one whose count the client cannot read,
goes to the backpack first; the host then sends at most 50 of it to the Cube and the rest stays in the backpack.
On the Maps and Bossing pages the host answers a take past 50 with a new item of 50, which a move request cannot follow.
There the guest sends D2R's shared stash withdrawal command, waits for the one new stack and sends that to the Cube.

## Guest stock withdrawals (#2191, #2130, #2131)

With the cursor empty, Ctrl + left click or the configured Shift + right click (on a stack without an upgrade) on Gems, Materials or Runes
asks for up to 50. Leave the tab open while the backpack updates. Each guest click makes one SDK
withdrawal request (#1423). If only four cells are free, at most four singles arrive. Click again after consolidation to take more.
RB + A keeps D2R's five singles.

The host checks the sender's backpack and the stock count byte around command 0x63. The guest must confirm
the same new item IDs after replication. The host checks the peer, backpack, bank and padlock again on the
game thread. A second activation, changed tab, conflicting inventory update or timeout cancels pending work.
Only ordinary, unmodified items with readable matching counts qualify. One SDK exchange replaces affected
stacks in their original backpack cells, giving them new runtime IDs. If it refuses, the singles stay in place.

## Regression check (#2123)

| Setup | Action | Expected |
|---|---|---|
| Level 99, Hell; Almanac in inventory; multiple unidentified inventory and Cube items, one in stash | Ctrl + right click an unidentified inventory item | Inventory and Cube identify together, stash item stays unidentified, Almanac remains |
| Same items, a scroll in the inventory, one in the belt and a tome with one charge instead of the Almanac | Ctrl + right click four unidentified items | Three identify, in that order; the tome stays with 0; the fourth click does nothing |
| An identified item | Ctrl + right click | Nothing: no drop |
| An unidentified item on a Shared page, alone and as a TCP/IP guest, just moved in or there since joining | Ctrl + right click | It identifies in its cell, one use is spent, no assertion |

Offline: `identify_check` covers the source order, the targets, the tooltip text and the config move; `guest_transfer_check` covers a guest's request.
