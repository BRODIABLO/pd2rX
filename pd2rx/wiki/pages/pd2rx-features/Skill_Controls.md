# Skill Controls

<!-- File name follows the FACTS "page: Skills" line: see INDEX-7c.md. -->

## Auras on the left skill slot

An aura on the left skill slot works beside the aura on the right slot. <!-- FACTS 3 "Left-click auras": changelog 63; pd2rx/companions/left-click-auras/README.md -->

## Swapping weapons while busy

You can press Swap Weapons while you attack, cast or use a skill. The game remembers the press and swaps when the animation ends. Until then, a held attack button stops repeating. <!-- register weapon-swap-queue-rules why -->

## Steering Whirlwind

Hold Whirlwind to steer it with the cursor or the left stick. It ends when you let go. PD2 spins in a fixed line. <!-- FACTS 3: register whirlwind-follows-cursor (#1430) -->

While you spin, the skill's mana cost is paid again every second. The spin ends when you have no mana. This works over TCP/IP too. <!-- plugin/core-rules/skill/whirlwind_follow.h ManaIntervalFrames=25, .cpp line 251 -->

<!-- open / left out: none. -->
