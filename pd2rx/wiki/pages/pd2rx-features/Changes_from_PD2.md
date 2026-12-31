# Changes from PD2

## Cube and items: what pd2rX changes

- While you use Whirlwind or a similar skill, you can right-click a potion in your backpack. PD2 does not allow that. <!-- register potion-uninterruptible-rule why: "PD2 still refuses a backpack right click on the client; pd2rX allows it" (#1409) -->
- A key and a rune (Eld to Ber) in the Cube give the rune below. You get three of the lower rune for Eld to Pul, and one for higher runes. PD2 has no downgrade. <!-- FACTS first Verdicts table: cubemain.txt 29 rows r02..r30 + key, qty 3 for r02..r21, 1 for r22..r30; register rune-downgrade (#1553) -->
- The Hellforge breaks in one click once Hephasto is dead. You need no soulstone or hammer. <!-- register hellforge-shortcut (#1380) -->

- Offline, weapon racks and armor stands give a fresh item base each game. <!-- FACTS 3 "Rack randomizer": register rack-randomizer (#856) -->
- Weapons and armor drop ethereal 7% of the time, 5% in PD2. Set items can be ethereal, as in PD2. Low quality items, indestructible items and items with no durability, such as bows, crossbows and Phase Blades, never drop ethereal. <!-- FACTS-Code-9b 1: D2Game +0xebb0/+0xec17 cmp 5 (durability, not low quality); pd2rX cmp eax,7 at 0x4434dd; ruffneckk-ethereal-item-rules.toml chance_percent=7, allow_set_items=true, allow_indestructible_items=false; register ethereal-drop-chance-7. pd2rX: tests at 0x4432f4 and 0x443304 come before the 7% roll (FACTS-Code-11e 1). -->

## Corruption

Corruption no longer rolls the weakest common bonuses. Their share goes to the other common rolls. <!-- FACTS "Corruption roll pool": register 2061-corruption-rolls (185 cubemain cells); docs right-click-corruption.md -->

## Rules that work as in PD2

These differ from PD2 Resurrected and Diablo II: Resurrected, not from PD2. <!-- FACTS note above "Cube and item rule changes" verdicts -->

- The Demonic Cube reroll keeps base defense, maximum durability, indestructible, requirement and shiny appearance. <!-- register demonic-cube-reroll (#1492, ProjectDiablo.dll 0x10366a20) -->
- The Cube refuses more: a Puzzlepiece on Unique or Set items, Larzuk's items on throwing potions, a second Fortification or event, a reroll or shard on a corrupted item, and items that cannot be ethereal. <!-- plugin/common/cube_refusals.h -->
- You cannot craft circlets. Only helm crafts exist, and they refuse a circlet. <!-- cube_refusals.h Refusal::CircletCraft -->
- A Skeleton Key in your inventory or Cube opens locked chests and doors without using up a key. <!-- plugin/core-rules/skill/skeleton_key.cpp (rkey) -->
- You can carry 5,000,000 gold at every level. <!-- core-rules/skill/gold_cap.cpp Cap=5000000 -->
- Using arrows, bolts and throwing weapons does not lower their quantity. <!-- core-rules/item/ammo_wear.cpp header -->
- Durability wears half as fast: weapons 2% and armor 5% (Diablo II: Resurrected uses 4% and 10%). Throwing weapons use 5%. When a throwing stack loses all its durability, it refills and you keep the stack. Only the last item of a stack is used up. <!-- ammo_wear.cpp header -->
- Magic items always have both a prefix and a suffix from item level 90 (charms), 85 (rings, amulets, jewels) or 65 (other items). Magic maps always have both. <!-- register affix-counts why (#1484, DLL 0x103855d0) -->
- Rare jewels get 4 affixes. Other rare items get at least 3, 4, 5 or 6 from item level 1, 45, 65 and 85. <!-- register affix-counts why (#1484, DLL 0x10384080) -->

<!-- open / left out:
- PD2's two-stack limit and quest item list are not in pd2rX (#1489): not written, it would need the PD2 rule itself
-->
