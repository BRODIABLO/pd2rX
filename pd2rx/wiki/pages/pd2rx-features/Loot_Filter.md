# Loot Filter

pd2rX has its own loot filter. It uses the same profiles as PD2 Resurrected. <!-- FACTS "Loot filter": companions/config/filter/pd2r-*.json; README.md "Loot filters" -->

## Profiles

There are seven: Starter, Regular, Semi-strict, Strict, Very Strict, Ultra Strict and Endgame. <!-- companions/config/filter/pd2r-*.json; changelog line 125 -->

Choose one at Esc > Loot Filter (HD mode). You can also turn filtering off. <!-- same -->

## Hidden items

Hold Ctrl to show and pick up hidden items. On a controller, hold LB. Gold is always picked up. <!-- plugin.cpp toggle "Ctrl Shows Hidden Items"; pickup.h -->

## High runes

- Vex, Ohm, Lo, Sur, Ber, Jah, Cham and Zod speak when they drop. You need a profile that has that sound, with Drop Sounds on. <!-- filter pd2r-*.json dropSound <Rune>_drop; register rune-drop-fx sounds.txt -->
- Runes from Lem to Zod glow and flash in HD. <!-- register rune-drop-fx files/data/hd/items/misc/rune/*.json -->
- Runes from Pul to Zod have larger labels and click boxes. <!-- register caleb-rune-clickboxes item-runes.json r21..r33 -->

## Sound

The filter has no volume slider of its own. Drop sounds follow the game's sound sliders. There is a "Drop Sounds" on/off setting. <!-- plugin/ruff-loot-filter/plugin.cpp toggles; line 1263 volume 1.0 -->
