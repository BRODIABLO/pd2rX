# Inventory hotkeys

core-ui's `hotkeys` part gives the inventory, stash and Cube PD2's mouse binds (#1567).
The table describes local play. Guest shortcuts are covered below.

| Action | Default | What it does |
|---|---|---|
| `drop` | Ctrl + right click | Drops the item at your feet, with the stash, Cube, trade or any other panel open |
| `stash` | Shift + right click | Moves the item to the stash, or back to the inventory; only with the stash panel open, on either button (with it shut the click stays D2R's, #2619). A Gems, Materials or Runes tab item goes to its tab cell and a map of the base the Maps tab shows goes onto the Maps tab, as Ctrl + click puts them (#1773, #1774) |
| `cube` | Ctrl + Shift + right click | Moves the item to the Cube (back from the Cube), even with the Cube closed and any other panel open. A stash stack past its max stack (50; stash tabs hold 255) sends 50 and the rest stays home (#2899): one SDK transaction when the SDK reads the count, else (map currency, boss parts: #1628) 50 made in the Cube and the source cut natively, each read back and undone on failure |
| `identify` | Shift + left click | With a Horadric Almanac in the inventory, identifies the clicked item plus all unidentified inventory and Cube items. A Tome of Identify (one charge, never its last) or Scroll of Identify identifies only the clicked item |

A full destination leaves the item in place. Stash moves require an open stash panel.
Local moves play the item drop sound; D2R plays it for an item that lands on the ground. Local identification plays the identify cursor sound.
Shift + left click on an identified item still equips it. The sections below describe which shortcuts
TCP/IP guests can use with the default bindings (#2130).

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

## Guest identify (#2130)

With an empty cursor, Shift + left click an unidentified item in your backpack, Cube or open
Personal stash page. Keep the source in your backpack. A Horadric Almanac identifies the
backpack and Cube together. Otherwise the shortcut uses a Tome of Identify with at least two charges,
then a loose scroll. It skips the last tome charge. The Almanac's host spell only sweeps the backpack
and Cube, so a stash target always uses a tome or scroll; with only an Almanac it stays unidentified.
Shared pages (on LAN the target click left a Shared item unidentified), custom pages and other binds are
outside this guest shortcut. An identified item keeps its normal click.

On build 95032 (Loader 1.4.0), the grid's left-click slot calls `ActivateInventoryGridWidget`.
Its item listener runs before the original grid action. The guest calls native inventory use once
and consumes the Almanac click. For a tome or scroll it returns Continue only after the grid's getters
report mode 5 and the selected client item. The original click then supplies the target. D2R checks
and spends the source on the host, including removal of a lone scroll. No plugin debit or destroy runs.
The use signature and the mode/source call pair each matched once in the 95032 image.

The cursor mode also tracks mouse animation. On 95032 the cursor update (`0x14e1d0`) enters mode 1
after five idle seconds. Mouse motion (`0x14fae0` → `0x14f380`) reverses the hand animation in mode 2.
The cursor table sends mode 2 back to 0. These three modes require an empty SDK cursor and no active
source for the shortcut. Mode 3 can carry an item. Modes 5 and 6 are targeting. All other modes
keep their native action.

LAN check with a host and one guest. Give the guest an unidentified backpack item, a Cube
item and a stash control, plus an Almanac, a two-charge tome and a scroll. Click the Cube item and
check the sweep and unchanged supplies. Stash the Almanac and repeat on two fresh targets. Expect one
tome charge spent, then the scroll gone with one charge still in the tome. Try another unidentified
item with only the last charge and check that it stays unidentified. Keep the inventory open between
clicks. Retrieve the Almanac with Shift + right click and repeat the sweep with the stash open.
Verify both inventories after rejoining, including the unchanged host and stash controls.

## Rebinding

`<game>\mods\<mod>\d2rloader\config\core-ui-hotkeys.toml` is written on first run. Each line is `action = "modifiers+button"`
(modifiers `shift`, `ctrl`, `alt`; button `left` or `right`; `off` turns an action off). Restart the game after a change.
`drop` must stay `ctrl+right` or be off. The tooltip labels name the default binds only. There is no Options > Controls
entry: the SDK input service binds keys, not mouse chords.

## Ordinary TCP/IP stash moves (#2130)

Guests can Shift + right click an ordinary backpack item to send it to the selected personal or shared stash tab.
The same click on a stored item sends it back to the backpack. Open both panels and leave the cursor empty.
The inventory padlock still protects the lower rows. Reserved items and pages keep their own routing.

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
Repeat with a full destination and a locked lower-row source. Both should leave the item in place.

## How

Left clicks arrive as the SDK's item interaction event. D2R sends none for a right click or for a click on a Gems, Materials
or Runes cell, so one SDK input listener (`binds/item_moves.cpp`, stage First) sees those before D2R acts (#1423). `getUiFocus`
names the item under the mouse or the pad's focus. A tab cell has no item handle: its widget name ends in the item code.
A click that is not a bind stays D2R's.

Local moves, drops and identify are SDK item transactions (`executeExistingItemTransaction`) on the game thread. A drop is one
`Place` to the ground. A Gems, Materials or Runes deposit is one transaction: a `Place` to the Advanced Stash, which counts any stack as
one item, and an `AdvancedStashChange` that adds the rest of the stack's count. A refusal moves nothing.
When the tab has less room than the stack, it takes what fits and the rest stays in its cell.
A local take from those tabs is one new stack of up to 50 (`withdrawAdvancedStashItem`), which then fills the carried stacks of
that item. Potions, tokens and shards make no stack, so they come out one at a time until one does not fit.
With the padlock on, a drop from rows 5-8 is refused for charms only. Identify sources are Almanac `rid`, tome `ibk` (never its last charge: the SDK cannot set a stack to 0, so D2R's own
right-click use spends that one) and scroll `isc`: the first one in the inventory is used.

Sounds play through the SDK. An item's drop sound id has no public source in SDK 0.6.0, so D2R's own lookup finds it.
`core-ui` logs up to 60 `item move:` lines per game process, each with the item, the destination and the result.
The `core-ui` console command also prints how many item sounds the plugin has played.

## Guest Cube moves and reserved deposits (#2130)

Ctrl + Shift + right click moves an item between the backpack and a carried Cube. The host resolves the sender on the game thread, checks the source cell, quantity, empty cursor and backpack lock, then runs the same Cube move or capped split. The guest plays the item's drop sound once the request is sent;
the host can still refuse it (a full Cube, a changed item), so check the Cube. Shift + right click on an eligible backpack item with Maps or Bossing open uses the same deposit request as Ctrl + click (#3322). Native drop and stock tab deposits keep their original paths.

On Personal or ordinary Shared pages, guests can Ctrl + Shift + right click any occupied cell of
nonstacking armor, weapons, rings, amulets, jewels and charms. Quest items and containers are excluded.
Carry the Cube, empty the cursor and leave room in it. Keep the stash open.
Plain stacks (stacked runes and gems, keys, tomes, arrows, throwing weapons) of up to 50 on Personal move
whole. A larger stack, a stock-tab stackable or a Shared-page stack (its count reads 0, #1820) stays put.
The item goes straight to the Cube by one request (#1423), with the results of the table above.
Reserved pages and stock stack tabs are outside this shortcut.

The plugin build reads item dimensions and stack flags from armor, weapons and misc tables. The host checks
the last occupied backpack row against the padlock, including items that cross into the charm rows.

LB + RB + A on a stash stack of up to 50 makes the same request. A larger stack, or one whose count the client cannot read,
goes to the backpack first; the host then sends at most 50 of it to the Cube and the rest stays in the backpack.
On the Maps and Bossing pages the host answers a take past 50 with a new item of 50, which a move request cannot follow.
There the guest sends D2R's shared stash withdrawal command, waits for the one new stack and sends that to the Cube.

## Guest stock withdrawals (#2191, #2130, #2131)

With the cursor empty, Ctrl + left click or the configured Shift + right click on Gems, Materials or Runes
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
| Level 99, Hell; Almanac in inventory; multiple unidentified inventory and Cube items, one in stash | Shift + left click an unidentified inventory item | Inventory and Cube identify together, stash item stays unidentified, Almanac remains |
| Same items, identify tome or scroll instead of Almanac | Shift + left click one unidentified item | Only clicked item identifies; one charge or scroll is spent |

Offline: `almanac_identify_check` exercises the operation collector with multiple inventory/Cube targets, an already identified item, a duplicate clicked target, and stash/equipment/custom-page exclusions.
