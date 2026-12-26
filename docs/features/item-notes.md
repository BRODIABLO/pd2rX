# Item Notes (BRODIABLO/Diablo#1535, #1536, #1538)

Extra tooltip lines on magic, rare, crafted and non-magic items and on maps. Options > Gameplay > Item Notes: Off, Hold key (default: Ctrl) or
Always; saved in `core-ui-item-notes.toml` beside core-ui's config. With Hold key, an item that
has notes shows "Hold Ctrl for item notes" until the key is held. The key is only read, never consumed.

The Options row is a static layout row. D2R hides a row there that holds no widget named after one of its own settings,
so the label has an empty `AutoPartyInvite` widget. core-ui's log says whether the row was added; `aa-settings-host`'s
log says whether D2R shows it when Options > Gameplay opens, and names each pick. The dropdown has no `onUpdateMessage`
in the layout: `aa-settings-host` sets it through the SDK, because a pick carries an index, which D2R's own `OpenPanel`
cannot read (BRODIABLO/Diablo#1801).

## Colours (BRODIABLO/Diablo#1832)

One rule for every note line, map notes included, written once in `Styled` (`plugin/common/item_notes/mode.h`):
a label, up to and including its colon, is gold and its value white, `(crafted:` being a second label; a line that
starts with a number has it white and its words gold (`1.48x Experience`); any other line is a how-to or a hint and is
grey. A later note writes plain text. Only names carry their own codes: runes orange, gems their glyph's colour, "Rare"
yellow, and boss damage elements the colours of the map's Immunities line (`MapTier<code>` strings; Fire is the same red
and Magic the same purple as the danger colours of map rolls). A runeword's name and level are its label, so codes in
its name string are dropped. Every line ends on white, as before.

## Lines

| Line | When |
| --- | --- |
| Affix Level: N (crafted: M) | every such item whose level the client knows; `crafted` where a craft row takes it, `rerolled` where a general reroll does (uncorrupted items) |
| Cube for crafting recipes | a magic or rare item a craft row takes (never a circlet); in the Cube, one line per rune and gem instead |
| Upgrade before corrupting: more sockets possible | uncorrupted, no sockets, and an upgrade row raises the sockets the corruption can give |
| Good for: D.Clone / Lucion / Rathma | identified rare or crafted gear (and magic amulets) within the boss limits |
| Max block: N dexterity | identified shields, for the local character |

Non-magic items (low quality, normal, superior), top to bottom:

| Line | When |
| --- | --- |
| Good base to corrupt: 50% to become a Rare | an ethereal normal or superior weapon the character's class picks, no sockets, never corrupted, item level 85 and affix level 75 or more. The chance is the share of the shard's rolls that make a rare, read from the corruption rows |
| Socket recipe: Ral + Amn + gem | no sockets, a base that can have some, and a rune and gem row that takes it (normal and superior). No maximum: D2RLoader shows it |
| Runewords that fit:, then Name (level): runes | empty sockets only. 5 lines outside the Cube and "+N more in the Cube", all of them inside it |

White, magic, rare and unique maps also get a boss damage line, an experience line and red or purple dangerous rolls:
[map notes](map-notes.md). Sets get no notes, uniques only as maps.

A runeword is listed when its `runes.txt` row is `complete`, not barred outside the ladder, its item types take the base
(with inheritance) and no excluded type does, and it has exactly as many runes as the item has sockets; of two rows with
the same runes the first counts, as in the game. The ladder columns are read as for a character outside the ladder. The
list is ordered by level, highest first, then by name. The level is the game's rule for the finished item: the highest of
the base's level, each rune's, and each granted skill's (a classless skill takes 6 more for a character of another
class), plus the item's added levels.

Brick bases: Barbarian glaives, spiculums, ghost glaives, mauls, war clubs, ogre mauls, pikes, lances, war pikes, short spears, simbilans and
balrog spears; Paladin flails, knouts, scourges, war hammers, battle hammers and legendary mallets; Amazon maiden,
ceremonial and matriarchal javelins; Assassin hatchet hands, fascias and war fists; Druid great, gothic and champion
axes. Source and credit: `NOTICE.md`.

The rules are `plugin/common/item_notes/` (host checks `plugin/tests/item_notes_check.cpp` and
`plugin/tests/item_notes_base_check.cpp`), the game side `plugin/core-ui/item_notes/`.

D2R sends the client an item's level only when its base has `ShowLevel` set, and level 1 otherwise. D2RLoader's
`display_item_levels` sets it on armor, weapons, rings, amulets, jewels and charms, not on maps. An item that reads
level 1 gets no affix level line, so maps never have one. The level sent stops at 99: an item made above that (uber
bosses are level 110) can craft higher than its note says until the character is saved and loaded.

Recipes, levels, socket limits, block values and stat ids are read from the mod's tables.
An item an op 30 row refuses for the reroll's ingredients (magic maps, PvP charms) gets no reroll level. A mirrored item gets no craft, reroll or upgrade line: the Cube takes it in no recipe (`cube_refusals.h`). The boss limits are in `boss_tags.h`; source and credit: `NOTICE.md`.

A new note is one function and one entry in `Notes` or `BaseNotes` (`plugin/common/item_notes/notes.h`); what it needs to know of the
item goes in `facts.h`.
