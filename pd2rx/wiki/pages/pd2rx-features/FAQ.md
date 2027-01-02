# FAQ

## What is pd2rX?
A mod for Diablo II: Resurrected that brings Project Diablo 2 to it, with changes of its own. See [[Changes from PD2]]. <!-- README.md -->

## What do I need?
- Diablo II: Resurrected 3.4.0 (build 95032) with Reign of the Warlock. <!-- pd2rx/docs/install.md "Needs" -->
- Windows 10 (22H2) or Windows 11, 64-bit. <!-- install.md "Needs" -->
- D2RLoader 1.4.2-beta. That exact version. <!-- install.md "Needs"; FACTS-Features "Install, launcher, version" -->

## Which character should I create?
Choose Reign of the Warlock to play the full PD2 gameplay port. <!-- README.md Install step 3 -->

## Where are my saves?
In %USERPROFILE%\Saved Games\Diablo II Resurrected\mods\pd2rX\. <!-- install.md "Settings and saves" -->

## I edited d2rloader.toml. What happens?
At game start, pd2rX adds any setting it needs. Your values stay, and a backup is kept. It then asks you to restart once. Two values are raised if too low: add_shared_tabs (below 19) and set_materials_limit (below 255). <!-- FACTS-Features Loader settings upkeep, attempt 3 -->

## Where do I change pd2rX's settings?
See [[Customization]] for the rows in Options, the keys and the files you can edit.

## Can I play with others?
Yes, over TCP/IP. See [[Multiplayer]]. <!-- README.md; FACTS-Features Multiplayer -->

## Are there loot filters?
Yes. Press Esc, then Loot Filter, in HD mode. There are seven profiles, and you can turn filtering off. See [[Loot Filter]]. <!-- FACTS-Features Loot filter -->

## How do I see more on an item?
Hold Ctrl for item notes. You can also set them to Always or Off under Options > Gameplay > Item Notes. See [[Item Notes]]. <!-- FACTS-Features Item notes -->

## Is there automatic pickup?
Yes, but it is off until you set it up. Press Ctrl+P to pick the items. See [[Quality of Life]]. <!-- FACTS-Features Automatic pickup -->

## What are the item hotkeys?
- Shift + right click: stash. <!-- plugin/core-ui/hotkeys.cpp DefaultFile -->
- Ctrl + Shift + left click: send to the Cube, or back. You need a Horadric Cube. <!-- same; FACTS Send-to-Cube -->
- Ctrl + right click: identify. <!-- same -->
- Shift + right click on the Horadric Cube: empty it into the backpack. <!-- plugin/core-ui/binds/cube_clicks.cpp Empty -->
- Shift + right click on a rune, gem, skull or small rejuvenation potion in the stash tabs: one Cube upgrade. <!-- plugin/core-ui/binds/stash_upgrade.cpp -->
- Shift+D: move gems, runes, materials, maps, boss items and gold to the stash. Maps in the Cube stay there. <!-- FACTS Stacks, deposit -->

See [[Stash and Inventory]].

## Do revives expire?
No. They stay until they are killed. See [[Companions]]. <!-- FACTS Summons: register revive-permanent -->

## Does my mercenary drink potions?
Yes. It has its own potion belt. Ctrl + Shift + left click sends it a healing or rejuvenation potion. See [[pd2rX Mercenaries]]. <!-- FACTS Mercenary: merc-belt -->

## Can I turn on ragdoll physics?
It is part of pd2rX. It works offline only. <!-- README.md line 83; register bundle-d2r-ragdoll -->

## Can storms hurt me?
Not by default. <!-- horror-night.toml [storm] direct_hits=false; FACTS Weather -->

<!-- Answers dropped until a release or launcher is published:
"How do I install and update it?" (install.md "Pending": nothing is published);
"How are versions numbered?" (describes releases);
the free disk space line (size of a launcher install);
"Back up this folder before you update" (there are no updates yet). -->
