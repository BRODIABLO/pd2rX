# pd2rX Maps

## Maps tab

Pick a map type in the top row. Every stored copy has its own cell, framed by quality: white, corrupted, rare or magic. A page holds 45. You take the exact map you want. <!-- FACTS "Maps and Bossing stash tabs": register 1709-maps-tab; docs/features/stash-affinity.md -->

- There is no limit of 50 per map. Only the space in your tier pages limits you. <!-- pd2rXChangelog line 354; register 1709 -->
- Normal maps stack to 50. Only equal maps stack. <!-- docs/features/map-system.md "Stacking" -->
- Magic, rare and fortified maps never stack. <!-- same -->
- Opening a map from a stack uses one. <!-- changelog line 173; register 1971-map-stack -->
- TCP/IP guests can use the Maps and Bossing slots. <!-- register 1709; docs stash-affinity.md #2191 -->
- Controller: LB/RB picks the map type, LB + LT/RT turns the page, and the D-pad moves between cells. <!-- changelog line 190 -->

## Magic maps

As in Project Diablo 2, Tier 1 to 3 maps can be magic. A magic map always has one prefix and one suffix. <!-- FACTS "Magic maps": docs/features/map-system.md line 38 (#1708, #1745); item/affix_counts.cpp -->

At item level 85 without magic find, about 80% of maps are normal or superior, 18% magic and 2% rare. <!-- same verdict; calculated from PD2's odds -->

## Map penalties

Very large speed or defense penalties no longer turn into bonuses. This applies to new maps only. Maps you already saved keep their old rolls. <!-- register 1800-wide-map-stats header -->

## Map portal

A map portal opened on the Harrogath waypoint appears beside it. <!-- register 1986-map-portal-waypoint -->

## Gheed on maps

- Gheed on a map still sells his Uniques after you have opened a town shop or gamble window. <!-- FACTS "Gheed on maps": map-system.md "After town Gheed" (#1565); changelog 188 -->
- His stock stays for the whole game. "Refresh Stock" does not replace it and takes no gold. <!-- map-system.md "Kept all game" (#1856, #1956); changelog 142, 158 -->

For map roll colors and experience lines, see Item Notes. <!-- FACTS "Item notes" rows; "Magic maps" experience row -->
