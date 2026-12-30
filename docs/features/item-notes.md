# Item Notes (BRODIABLO/Diablo#1535, #1536, #1538, #1540, #1629)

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
starts with a number, `~` before it or not, has it white and its words gold (`1.48x Experience`, `~1.2x at Level 98`);
any other line is a how-to or a hint and is grey. A later note writes plain text. Only names carry their own codes: runes orange, gems their glyph's colour, "Rare"
yellow, and boss damage elements the colours of the map's Immunities line (`MapTier<code>` strings; Fire is the same red
and Magic the same purple as the danger colours of map rolls). A runeword's name and level are its label, so codes in
its name string are dropped. Every line ends on white, as before.

## Lines

| Line | When |
| --- | --- |
| Affix Level: N (crafted: M) | every such item whose level the client knows; `crafted` where a craft row takes it, `rerolled` where a general reroll does (uncorrupted items) |
| Craft at level N+ for affix level M+ | a craft base whose craft at your level stays under the affix level wanted on its kind; see [Craft levels](#craft-levels) |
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
[map notes](map-notes.md). Sets and uniques get only the skill total (uniques also as maps).

## Highlights (BRODIABLO/Diablo#1629, #1905)

An identified item with a very high roll, or a magic or rare jewel worth keeping, shows the item's own line of the stat
that earned it in orange. No line is added. It needs no key: it shows on Hold key and on Always, and not on Off. Red and
purple stay reserved for danger. A highlighted line that a corruption added or changed turns orange, not red.

| Highlighted line | On | Shows from |
| --- | --- | --- |
| Enhanced Damage | rare and crafted weapons | 300 (bows and crossbows 315); 250 below character level 80 |
| Enhanced Damage | magic weapons | 300 (bows and crossbows 315); 250 on exceptional and elite ones below level 80; a thrusting dagger 400 |
| The Amplify Damage or Lower Resist proc | magic, rare and crafted weapons | chance 10; 8 below character level 60. On casting: staves, a magic one with 30 faster cast rate |
| Enhanced Damage | magic, rare and crafted body armor | 100 (magic with 10 damage reduction, or 180) |
| Enhanced Damage | magic, rare and crafted shields with 10 damage reduction | 100 |
| Physical damage reduction | magic body armor and shields | 20; 14 below level 87; any with 100 enhanced damage |
| Physical damage reduction | rare and crafted body armor and shields | 8; any below level 90 |
| Physical damage reduction | unique and set with the damage reduction corruption | any |
| The maximum resistance lines | rare and crafted amulets | all four 2. With 40 life, 15 strength or 15 dexterity; 5 faster cast rate, 10 all resistances or 20 of one; +2 to a class or skill tab |
| The maximum resistance lines | rare and crafted belts | all four 2, with 30 life or 15 strength; 8 damage reduction, 17 hit recovery, 10 cast rate or 25 poison length; 20 of one resistance |

Staves, wands and orbs have no damage highlight.

A jewel is highlighted for the first of these it qualifies for, never two. ED is enhanced damage, "flat" is minimum plus
maximum damage.

| Reason | Magic jewel | Rare jewel | Orange lines |
| --- | --- | --- | --- |
| Physical | ED 30 and attack speed, or flat 25, or ED + flat 48 | ED 30 and two extras (*), or flat 25, or ED + flat 45, or 34 with 30 open wounds damage or 25 demon or undead damage, or 30 with 80 open wounds damage | the stats of every limit above it meets |
| Fire, Light, Cold or Poison skill damage | 5, with attack speed or lower requirements | 5, with lower requirements or life or mana per kill, or two of: hit recovery, 7 strength, dexterity or energy, 25 of one resistance, 20 mana | that skill damage |
| Magic skill damage | 5, with attack speed, hit recovery or lower requirements | 5 | that skill damage |
| All Resist | 10, with hit recovery, 15 life, lower requirements, 6 strength or dexterity, attack speed, flat 10 or magic find | 9 and two of: hit recovery, 7 strength, dexterity or energy, 25 of one resistance, 2 life or mana per kill, lower requirements, 10 magic find, 20 gold find | the resistances |
| Caster | - | life and mana per kill, one of them 3 | both per kill lines |

(*) lower requirements, 5 strength, 5 dexterity, 50 attack rating, hit recovery, 20 of one resistance, 15 magic find,
flat 10, 3 life or mana per kill, 5 all resistances, 25 gold find.

Lines are found by the game's own strings (`itemstatcost.txt` names them; the engine's enhanced damage and damage range
strings are listed in `highlights.h`), in the tooltip editor, the same one that colours map rolls. Without it there is no
highlight, and core-ui's log says so. The status command counts highlighted texts and stats whose line was not found.
The source filter's amulet rule names fire, cold and poison for "20 of one" while its comment names lightning too; all
four count here. Warlock skills count like any class's.

## Skill totals, weapon swap and boss entry items (BRODIABLO/Diablo#1540)

`Total: +6 Bone Spear, +4 Attract` adds the all skills, class, skill tab, single skill, granted skill and element bonuses
of one identified item for your class. It shows the skills that reach +4, highest first, at most 3. A skill is a
total only when at least two of those bonuses raise it: one bonus alone, or two that raise different skills, gives no
line. A tab whose skills all have the same total is named once, as the game names it: `+4 Poison and Bone skills`,
`+4 Curses`.
A granted skill of your own class counts 3 at most, as in the game.

`Weapon swap: <skill>, <why>` shows on a normal or magic item that is not a runeword, below the character level:

| Class | Item | Skill bonus | Below level |
| --- | --- | --- | --- |
| Paladin | scepter | +2 or more Conviction or Fanaticism | 40 |
| Paladin | scepter | Vigor +1 / +2 / +3 | 20 / 25 / 30 |
| Paladin | scepter | Cleansing +1 / +2 / +3 | 15 / 20 / 25 |
| Paladin | scepter | Meditation +1 / +2 / +3 | 25 / 30 / 30 |
| Necromancer | wand or head | Desecrate, any bonus | 25 |
| Sorceress | staff or orb, no all skills, class or matching tab bonus | Cold Enchant +2 / +3 | 10 / 30 |
| Sorceress | staff or orb, no all skills, class or matching tab bonus | Enchant Fire +2 / +3 | 25 / 30 |

The Voidstone, the Vision of Terror and the Shadow of Hatred show the stats advised for their boss at the tier the item
is set to. Uber Tristram's Pandemonium Talisman and the Uber Ancients map have no list: the source filter advises none.

## Craft levels

The level is the lowest at which the first craft row that takes the item reaches the affix level wanted on its kind.
No line when your level already reaches it or no level can.

| Affix level wanted | Kinds |
| --- | --- |
| 90 | amulets |
| 80 | belts |
| 76 | rings |
| 75 | body armor and shields; bows, crossbows, throwing axes and knives, Amazon javelins; maces, morning stars and flails |
| 65 | helms; barbarian, druid and necromancer headgear; boots |
| 59 | gloves |
| 56 | swords, axes, polearms, spears and other javelins; hammers and mauls; the Truncheon and the Tyrant Club |
| 50 | staves, orbs, wands other than the basic three; the claws Hatchet Hands, Fascia, War Fist, Blade Talons, Greater Talons and Runic Talons; the War Scepter; the Club, Spiked Club, Cudgel and Barbed Club |

Other claws, other scepters, daggers and circlets have no line.

The weapon groups follow `Erazure-Main.filter` at commit `dd84bfbde`. Its 56 rule (line 11476) reads
`MACE !TMACE !(clb OR 9cl OR spc OR 9sp)`: `MACE` is every club, mace and hammer, `TMACE` is the item type mace (its
75 rule, line 11470), and the four named clubs are in its 50 rule. The group names are those of Project Diablo 2's
filter engine (`Project-Diablo-2/BH` at `66acd03d`, `Item.cpp`).

## The upgrade note (BRODIABLO/Diablo#1385, #1540)

The note `core-ui` draws above the gold bar also states the strength and dexterity the upgraded item will require (its
requirement percent applied, 10 less when ethereal) and `Next: <base>`, the base it becomes. It does not follow the Item
Notes setting.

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

The rules are `plugin/common/item_notes/` (host checks `plugin/tests/item_notes_check.cpp`,
`plugin/tests/item_notes_base_check.cpp`, `plugin/tests/item_notes_totals_check.cpp` and
`plugin/tests/item_notes_highlights_check.cpp`), the game side `plugin/core-ui/item_notes/`.

D2R sends the client an item's level only when its base has `ShowLevel` set, and level 1 otherwise. D2RLoader's
`display_item_levels` sets it on armor, weapons, rings, amulets, jewels and charms, not on maps. An item that reads
level 1 gets no affix level line, so maps never have one. The level sent stops at 99: an item made above that (uber
bosses are level 110) can craft higher than its note says until the character is saved and loaded.

Recipes, levels, socket limits, block values and stat ids are read from the mod's tables.
An item an op 30 row refuses for the reroll's ingredients (magic maps, PvP charms) gets no reroll level. A mirrored item gets no craft, reroll or upgrade line: the Cube takes it in no recipe (`cube_refusals.h`). The boss limits are in `boss_tags.h`, the highlights in `highlights.h`; source and credit: `NOTICE.md`.

A weapon's own totals leave `item_maxdamage_percent` out (measured), so the highlights add it up from the item's stat
lists, socketed jewels included. itemstatcost `damagerelated` alone does not say which: `item_skillonhit` has it too and
reads from the totals.

A new note is one function and one entry in `Notes` or `BaseNotes` (`plugin/common/item_notes/notes.h`); what it needs to know of the
item goes in `facts.h`.
