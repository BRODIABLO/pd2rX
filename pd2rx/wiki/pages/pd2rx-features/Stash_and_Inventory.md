# Stash and Inventory

## Moving items

Default mouse shortcuts: <!-- FACTS "Stacks" and "Send-to-Cube": plugin/core-ui/hotkeys.cpp DefaultFile, LoadConfig defaults -->
- Shift + right click: to the stash.
- Ctrl + Shift + right click: to the Cube, and back. It works with the Cube open or closed.
- Ctrl + right click: identify.

An item you Ctrl + click into the open Cube goes to its bottom right. <!-- register core-ui-cube-fill: cube-fill-rule why, cube-fill-hook verify -->

You need a Horadric Cube in your backpack or stash to send items to the Cube. <!-- hotkeys.cpp Run job, cube_owner::Owned (#1792) -->

You can change the shortcuts in d2rloader\config\core-ui-hotkeys.toml. Restart the game after that. <!-- docs/features/inventory-hotkeys.md; FACTS "Send-to-Cube shortcut" -->

On a controller, LB + RB + A sends a stash stack to the Cube, up to 50. <!-- docs inventory-hotkeys.md "Guest Cube moves"; binds/item_moves.cpp ModifierAndRbHeld -->

## Deposit button

The Deposit Materials button is in the inventory panel, left of your gold. Click it with the stash open. It is for keyboard and mouse. You can also press Shift+D (change it in Controls, under Stash Page Grid). <!-- plugin/stash-page-grid/README.md "Deposit Materials"; LIVE-1 A10 -->

It moves: <!-- same; core-ui stash_affinity_parts/deposit_all.cpp -->
- Gems, runes and materials, from your backpack and from a Cube in it.
- Maps, map materials and boss items, to their Maps and Bossing tabs. Maps inside the Cube stay there, including the four boss entry items.
- Your gold: to the personal stash, then to the shared tabs.

## Stacks

- With a full backpack, Ctrl + click adds a map, material or Bossing item to its stored stack. <!-- pd2rXChangelog line 175; register 1739-full-bag-merge -->
- Cube recipes count a stack as its quantity. Tomes, throwing weapons and ammo count as one. <!-- register cube-stacks-count-one -->
- Ctrl + left click splits a stack. On a controller, press LB + A. TCP/IP guests can split too. Tomes, throwing weapons and ammo never split. <!-- docs inventory-hotkeys.md; registers pad-stack-split, guest-stack-split; changelog line 31 -->
- You can socket from a stack you hold. It takes two clicks. The first click splits: one stays on the cursor, the rest goes to your inventory. The second click sockets it. <!-- docs/features/socket-stacks.md; plugin/core-rules/socket_rules.cpp -->

## Shared stash

You can have up to 993 shared pages, with names and colors (Reign of the Warlock characters). If you set your own page count, it is kept. <!-- FACTS "Shared stash": companions/manifest.json add_shared_tabs 995 (7 reserved for Maps/Bossing); plugin/stash-page-grid/README.md "1 to 993" -->

## Page grid and search

- A page grid beside the stash lets you jump between pages. Right-click a page to give it a note and a color. <!-- plugin/stash-page-grid/README.md "What it does" -->
- Search finds items by their stat text. It understands &, |, - or !, quality, socket and stat shorthands, and "dupe". <!-- same README -->
- Ctrl + mouse wheel turns shared pages. Ctrl + Shift + mouse wheel changes stash tabs. <!-- same README -->
- On a controller, LB + LT or LB + RT turns shared pages. <!-- pd2rXChangelog line 32 -->
