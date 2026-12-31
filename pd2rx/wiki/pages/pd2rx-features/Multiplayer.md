# Multiplayer

pd2rX can be played over TCP/IP. <!-- README.md (7b FAQ evidence) -->

## What TCP/IP guests get

- Your revives, summons and bound demons come back when you join a game again. See [[Companions]]. <!-- FACTS 3 "Multiplayer": registers guest-record (#1336), bind-and-summon; changelog 196-199 -->
- Chests, rocks, weapon racks and armor racks open as you walk near them. <!-- FACTS 3 row 1 "chests open on approach"; changelog 197 -->
- The stash Search shows set, unique and rare item names. <!-- FACTS 3 row 1 "item names in Search"; changelog 198 -->
- /set-home, cosmetics, kill statistics and time played are kept on your own computer. No setup is needed. <!-- register guest-progress (#1674); changelog 353 -->

## Shared Waypoints

Your offline characters can share waypoints. <!-- register shared-waypoints (#853, #1340) -->
- The characters must use the same save folder, the same mode (Softcore or Hardcore) and the same difficulty. <!-- same -->
- A town waypoint is never shared. An act opens only after you used its town waypoint yourself. <!-- plugin/core-rules/shared_waypoints/policy.h Eligible: town waypoints never inherited -->
- Waypoints behind a quest are never shared: Palace Cellar, Arcane Sanctuary, Canyon of the Magi, Durance of Hate Level 2, Halls of Pain and Worldstone Keep Level 2. <!-- policy.h QuestGates slots 15, 16, 17, 26, 35, 38 -->
- In TCP/IP games, each guest gets only their own discoveries. <!-- changelog "In TCP/IP games, Shared Waypoints works" -->

## Checking who a guest is

An optional LAN relay can verify who a TCP/IP guest is. <!-- register lan-identity-relay; changelog 37 -->

<!-- open / left out:
- whispers and /g chat: a PD2R League feature (docs/features/account-whispers.md), not a pd2rX statement
-->
