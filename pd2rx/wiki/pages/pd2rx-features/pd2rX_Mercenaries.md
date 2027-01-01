# pd2rX Mercenaries

## Potion belt

Your mercenary has its own potion belt on the mercenary panel, and drinks from it. <!-- FACTS 3 "Mercenary": register merc-belt; changelog 21 -->
- The belt has 4 columns. It has as many rows as the belt your mercenary wears: one row with no belt, up to four. <!-- plugin/merc-belt/plugin.cpp BeltRows (place.owner = mercenary); policy.hpp RowsOf -->
- By default your mercenary drinks a healing potion below 50% life and a rejuvenation potion below 25%. You can change these values or turn them off in Options. <!-- policy.hpp Settings -->
- Ctrl + Shift + left click sends a healing or rejuvenation potion to the mercenary. The same click sends it back. <!-- changelog 351; register merc-belt why -->
- The belt works for the host and for TCP/IP guests. Every player needs the same version. <!-- FACTS 3 row 1: register merc-belt -->

## In town

A mercenary does not die in town from lingering damage. It stays at 1 life. <!-- register prevent-merc-death-in-town (#854, #745) -->

## Splash

Your mercenary uses your [[Splash Tiers|splash tier]]. <!-- FACTS 3 "Splash tiers": splash_ladder.h SummonCap (#1935) -->

<!-- open / left out: none. -->
