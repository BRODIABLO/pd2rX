# Quality of Life

## Automatic pickup

Press Ctrl+P to choose which items are picked up for you. Automatic pickup is off, and nothing is selected, until you set it. <!-- FACTS "Automatic pickup": companions/config/ruffneckk-auto-pickup.toml enabled=false; plugin/auto-pickup/README.md -->

Runes, gems and materials you pick up fill a stack to 50. The rest goes into a new inventory space. <!-- misc.txt maxstack 50; pd2rXChangelog.md:22; register 1828-automatic-pickup -->

## Auto interact

Nearby chests, rocks, weapon racks, armor racks and corpses open by themselves. This is on by default, while you stand or walk. It also works for TCP/IP guests. <!-- ruffneckk-auto-pickup.toml [auto_interact]; README -->

- Locked chests do not open this way. <!-- same -->
- Barrels open only while standing, at the normal kick reach. <!-- plugin/auto-pickup/README.md first paragraph -->
- The reach is short: 4 map units by default. You can set it from 1 to 20, or 0 for the game's own reach. These units are not yards. <!-- ruffneckk-auto-pickup.toml interact_range comment -->

## Casting in town

You can cast Teleport, Hurricane and Armageddon in town. Hurricane and Armageddon do no damage there and keep running when you leave. <!-- skills.txt InTown 1; register town-casts-* (#2056) -->

## Potions during Whirlwind

Potions work while you use Whirlwind and similar skills. Use them from your belt, or right-click them in your backpack. <!-- register potion-uninterruptible-rule; pd2rXChangelog line 54; potion_state54.h UsePasses (belt and backpack potions) -->

## Faster buying

Left-click buys an item without a Yes/No window. <!-- register faster-buying: vendorpanellayouthd.json zero-delay TimerWidget -->

## Safe after a loading screen

After a loading screen nothing hurts you until you act. <!-- plugin/core-rules/skill/safe_arrival.cpp (BRODIABLO/Diablo#2057) -->
- It starts when you join a game or arrive by waypoint, portal, stairs, door or an NPC's ride. Walking into the next area or casting Teleport does not start it. <!-- plugin/core-rules/skill/safe_arrival.h At, Leaving -->
- You take no damage, and monsters cannot curse, poison, chill or slow you. Poison you already had does no damage. <!-- safe_arrival.cpp OnHit, OnBlow, OnTick, OnState -->
- A monster's hit that is stopped this way can still drain your mana. <!-- pd2rx/docs/safe-arrival.md -->
- It ends when you move, attack, cast, change a skill, or use an item or object, and after 60 seconds at most. <!-- safe_arrival.h ActOf, Longest -->
- Gold that is picked up by itself does not end it. <!-- safe_arrival.cpp OnCommand, NotGold -->
- Each of your summons is safe until it hits something. So is your mercenary in single player. <!-- safe_arrival.h Fought; safe_arrival.cpp PlayerBehind -->
- On TCP/IP each player has their own protection, and the host's setting counts for everyone. You can turn it off: see [[Customization]].

## Iron Golem item

The item you made an Iron Golem from always comes back to you: when you unsummon the golem, when you make a new one, when the golem dies and when you die. <!-- plugin/core-rules/skill/iron_golem_item.h Moment; register iron-golem-item (#2054) -->

- It goes to your inventory. With no room there, it drops on the ground by the golem, or by you. <!-- iron_golem_item.h MakePlan -->
- It is the same item, with its stats and its socketed items. <!-- unsummon.cpp ItemCopy -->
- A chat line names the item and says where it went. <!-- iron_golem_item.h ChatLine -->
- Save and Exit keeps the golem. You get nothing back then. <!-- unsummon.cpp, "Save and Exit gives nothing back" -->

## Damage numbers

- Damage numbers pop up over the monsters you hit, colored by damage type. Guests in your game see them too. <!-- FACTS 3 "Damage numbers": register floating-damage; changelog 359 -->
- Poison, bleed and burning show one running total beside the monster. <!-- changelog 360 -->
- Shift+Z turns the numbers on or off. You can change the key in Options > Controls. <!-- Suite b30cbad9 plugins/floating-damage/src/plugin.cpp RegisterInputAction -->

## Death Summary

When you die, the Death Summary names the sources of the damage, the hits and the burning. <!-- register death-recap (#1439); changelog 65 -->
