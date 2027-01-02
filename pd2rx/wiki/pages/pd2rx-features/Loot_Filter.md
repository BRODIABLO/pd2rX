# Loot Filter

pd2rX has its own loot filter. It uses the same profiles as PD2 Resurrected. <!-- FACTS "Loot filter": companions/config/filter/pd2r-*.json; README.md "Loot filters" -->

## Profiles

There are seven: Starter, Regular, Semi-strict, Strict, Very Strict, Ultra Strict and Endgame. <!-- companions/config/filter/pd2r-*.json; changelog line 125 -->

Choose one at Esc > Loot Filter (HD mode). You can also turn filtering off. <!-- same -->

## Your own changes

You can change single items or groups of items on top of any of the seven profiles, without editing the profile. Write them in `d2rloader\config\loot-filter-changes.json`. There is no menu for this yet. <!-- plugin/ruff-loot-filter/rules/personal_changes.h ParseChanges -->

```
{
  "version": 1,
  "groups": { "runes.5": { "level": "hide" } },
  "items": { "runes.5/r08": { "level": "good" } }
}
```

- Group ids and item codes are listed in `d2rloader\config\loot-filter-categories.json`. <!-- companions/config/loot-filter-categories.json -->
- The levels are `chase`, `high`, `notable`, `good`, `show` and `hide`. <!-- personal_changes.h Levels -->
- Gold is the group `misc.gold`. A change keeps the smallest pile your profile shows, unless you hide gold. <!-- personal_changes.h Apply goldMin -->
- An item's setting beats its group's. Your changes stay when you switch profiles. <!-- plugin/tests/loot_changes_check.cpp CheckChanges -->
- Your own filter files are not changed by this file. <!-- personal_changes.h StrictnessOf -->
- The game applies an edit of the file while you play, with Reload Edited Filters on. <!-- plugin.cpp Poll -->
- If the file is damaged, it is renamed to `loot-filter-changes.damaged.json` and the profile works without it. <!-- personal_changes.h SetAside -->

## Hidden items

Hold Ctrl to show and pick up hidden items. On a controller, hold LB. Gold is always picked up. <!-- plugin.cpp toggle "Ctrl Shows Hidden Items"; pickup.h -->

## High runes

- Vex, Ohm, Lo, Sur, Ber, Jah, Cham and Zod speak when they drop. You need a profile that has that sound, with Drop Sounds on. <!-- filter pd2r-*.json dropSound <Rune>_drop; register rune-drop-fx sounds.txt -->
- Runes from Lem to Zod glow and flash in HD. <!-- register rune-drop-fx files/data/hd/items/misc/rune/*.json -->
- Runes from Pul to Zod have larger labels and click boxes. <!-- register caleb-rune-clickboxes item-runes.json r21..r33 -->

## Sound

The filter has no volume slider of its own. Drop sounds follow the game's sound sliders. There is a "Drop Sounds" on/off setting. <!-- plugin/ruff-loot-filter/plugin.cpp toggles; line 1263 volume 1.0 -->
