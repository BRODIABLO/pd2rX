# Campaign Changes

## Monsters

- Some areas have more regular and elite packs. <!-- FACTS 3 "Campaign monsters": pd2rX change, register balanced-density (MonDen, MonUMin/Max on levels.txt rows) -->
- Some regular monster groups are larger. <!-- same: monstats MinGrp/MaxGrp, 97 rows -->
- Campaign and map monsters move a little faster, wait less, notice you from farther away and attack more readily. Their damage, life and defense are not raised for this. Bosses have their own rules. <!-- FACTS 3: register campaign-difficulty; pd2rx/docs/campaign-difficulty/balance.md -->
- In Nightmare and Hell, random unique monsters pick five modifiers with different odds. Mana Burn, Teleportation and Spectral Hit are rarer, and Multiple Shots is more common. Aura Enchanted is more common in Hell. <!-- FACTS-Features-7e "Five unique modifiers": monumod.txt upick (N)/(H) -->

## Experience at levels 20 to 24

This works as in PD2. A player of level 20 to 24 gets less experience from much stronger monsters: <!-- FACTS 3 "Low-level XP as PD2": plugin/core-rules/skill/level_xp.cpp (#2026); changelog 227 -->
- Full experience up to 2 levels above you.
- Three quarters from 3 to 8 levels above, and at levels 23 and 24 also 9 levels above.
- About 5% from 9 levels above at levels 20 to 22, and from 10 levels above at levels 23 and 24. <!-- plugin/common/level_xp.h Factor: clamp((3p/(p+5d))*256-64, 13, 256), integer division (read 7f) -->

Mercenaries are not affected. <!-- same: "hirelings none" -->

## Quest shortcuts

- Alkor takes the Jade Figurine directly and gives you the Potion of Life at once. Meshif no longer trades the Golden Bird. <!-- FACTS 3 "Quest shortcuts": registers golden-bird-straight-to-alkor, quick-golden-bird-reward -->
- If you still need the quest and have no potion from Malah, one click thaws Anya. Her scroll and your class item are still given in town. <!-- register anya-thaws-on-touch (#1378) -->
- After Duriel, click Meshif. He runs Jerhyn's line and offers you the trip. <!-- register meshif-sails-without-jerhyn (#1379) -->

<!-- open / left out: none. -->
