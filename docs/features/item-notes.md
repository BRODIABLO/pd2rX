# Item Notes (BRODIABLO/Diablo#1535)

Extra tooltip lines on magic, rare and crafted items. Options > Gameplay > Item Notes: Off, Hold key (default: Ctrl) or
Always; saved in `core-ui-item-notes.toml` beside core-ui's config. With Hold key, an item that
has notes shows "Hold Ctrl for item notes" until the key is held. The key is only read, never consumed.

The Options row is a static layout row. D2R hides a row there that holds no widget named after one of its own settings,
so the label has an empty `AutoPartyInvite` widget. core-ui's log says whether the row was added; `aa-settings-host`'s
log says whether D2R shows it when Options > Gameplay opens, and names each pick. The dropdown has no `onUpdateMessage`
in the layout: `aa-settings-host` sets it through the SDK, because a pick carries an index, which D2R's own `OpenPanel`
cannot read (BRODIABLO/Diablo#1801).

| Line | When |
| --- | --- |
| Affix Level: N (crafted: M) | every such item whose level the client knows; `crafted` where a craft row takes it, `rerolled` where a general reroll does (uncorrupted items) |
| Cube for crafting recipes | a magic or rare item a craft row takes (never a circlet); in the Cube, one line per rune and gem instead |
| Upgrade before corrupting: more sockets possible | uncorrupted, no sockets, and an upgrade row raises the sockets the corruption can give |
| Good for: D.Clone / Lucion / Rathma | identified rare or crafted gear (and magic amulets) within the boss limits |
| Max block: N dexterity | identified shields, for the local character |

The rules are `plugin/common/item_notes/` (host check `plugin/tests/item_notes_check.cpp`), the game side
`plugin/core-ui/item_notes/`.

D2R sends the client an item's level only when its base has `ShowLevel` set, and level 1 otherwise. D2RLoader's
`display_item_levels` sets it on armor, weapons, rings, amulets, jewels and charms, not on maps. An item that reads
level 1 gets no affix level line, so maps never have one. The level sent stops at 99: an item made above that (uber
bosses are level 110) can craft higher than its note says until the character is saved and loaded.

Recipes, levels, socket limits, block values and stat ids are read from the mod's tables.
An item an op 30 row refuses for the reroll's ingredients (magic maps, PvP charms) gets no reroll level. A mirrored item gets no craft, reroll or upgrade line: the Cube takes it in no recipe (`cube_refusals.h`). The boss limits are in `boss_tags.h`; source and credit: `NOTICE.md`.

A new note is one function and one entry in `Notes` (`plugin/common/item_notes/notes.h`); what it needs to know of the
item goes in `facts.h`.
