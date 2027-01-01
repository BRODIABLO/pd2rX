# Item Notes

pd2rX adds extra lines to item tooltips.

## Settings

Go to Options > Gameplay > Item Notes. Choose Off, Hold key (the default) or Always. <!-- FACTS "Item notes and tooltip extras": plugin/common/item_notes/mode.h Mode, DefaultMode -->

With Hold key, hold Ctrl to see the notes. The key cannot be changed. <!-- item_notes.cpp CtrlHeld (VK 0x11) -->

A controller has no Ctrl key. Choose Always to see the notes with a controller. <!-- mode.h Shows; no pad input -->

## What the notes show

Notes appear on magic, rare, crafted and non-magic items, and on maps. <!-- docs/features/item-notes.md "Lines"; notes.h Compose -->

Depending on the item, you can see:
- The affix level, and the level a craft gives it. <!-- notes.h:73-81 "Affix Level: N (crafted: M)" -->
- The character level you need to craft a base to a wanted affix level. <!-- notes.h:104-119 "Craft at level N+ for affix level M+" -->
- "Cube for crafting recipes" on a magic or rare item that a craft takes. In the Cube, the recipes are listed. <!-- notes.h:138-166; docs item-notes.md Lines -->
- "Upgrade before corrupting" when an upgrade would allow more sockets. <!-- notes.h:171 -->
- "Good for:" boss names on gear that fits their limits. <!-- notes.h:185; docs item-notes.md Lines (D.Clone / Lucion / Rathma) -->
- The dexterity you need for max block, on shields. <!-- notes.h:197 -->
- On non-magic items: "Good base to corrupt", a socket recipe, and runewords that fit the empty sockets. <!-- notes.h:208, 222, 241 -->

## Highlights

A very high roll shows its line in orange. So does a jewel worth keeping. It needs no key, but it does not show when Item Notes is Off. <!-- FACTS: docs item-notes.md "Highlights"; item_notes.cpp PaintHighlights -->

| Line in orange | On | Shows from |
|---|---|---|
| Enhanced damage | rare and crafted weapons | 300 (bows and crossbows 315), or 250 below level 80 |
| Enhanced damage | magic weapons | 300 (bows and crossbows 315). 250 on exceptional and elite ones below level 80. Thrusting daggers 400 |
| Amplify Damage or Lower Resist proc | magic, rare and crafted weapons | chance 10, or 8 below level 60. Casting procs count only on staves; a magic staff also needs 30 faster cast rate |
| Enhanced damage | magic, rare and crafted body armor | 100. Magic ones need 180, or 10 damage reduction |
| Enhanced damage | magic, rare and crafted shields | 100 with 10 damage reduction |
| Damage reduction | magic body armor and shields | 20, or 14 below level 87, or any with 100 enhanced damage |
| Damage reduction | rare and crafted body armor and shields | 8, or any below level 90 |
| Damage reduction | unique and set body armor and shields | when a corruption added it |
| Maximum resistances | rare and crafted amulets | all four 2, with +2 class or tree skills, and 40 life, 15 strength or 15 dexterity, and 5 faster cast rate, 10 all resistances or 20 of one |
| Maximum resistances | rare and crafted belts | all four 2, with 30 life or 15 strength, and 8 damage reduction, 17 faster hit recovery, 10 faster cast rate or 25 poison length reduction, and 20 of one resistance |

Staves, wands and orbs have no damage highlight. <!-- highlights.h WeaponDamage, Procs, ArmorDamageLine, ReductionLine, MaxResLine -->

A magic or rare jewel is worth keeping for strong damage, skill damage, all resistances, or (rare only) life and mana per kill. <!-- highlights.h PhysicalMarks, Jewel -->

## Maps

While the notes show, maps also have experience lines. Dangerous rolls are red or purple. <!-- FACTS "Item notes" and "Magic maps" rows: item_notes.cpp PaintMap only if notes::Shows; docs/features/map-notes.md -->

## Runes, keys and materials

Runes, keys, materials and the Worldstone Shard have a description. It always shows. <!-- register material-text (#1537): misc.txt spelldesc/spelldescstr -->

## Upgrade recipes

Unique, set, rare and crafted items that can be upgraded show the Cube recipe and the level needed. This shows even when Item Notes is Off. Recipe names are in English. <!-- plugin/common/upgrade_note.h; item_notes.cpp UpgradeText runs before the Off check -->

## Ground and vendor tags

### Holy Grail

A purple [GRAIL] after a ground name marks a Unique or Set item that this character has not recorded yet. <!-- FACTS: docs/features/ground-tags.md "[GRAIL]"; plugin/common/ground_tags/tags.h:176 -->

### Sell value

Some items that sell well get a price tag before their name. <!-- ground-tags.md; tags.h SellTag -->

The tag can be on magic and rare gear, jewelry, jewels, charms and quivers. It can also be on non-magic weapons, pelts and shrunken heads. It is never on unidentified, corrupted, runeword, unique, set or crafted items, or on runes, gems, maps, keys, quest items or Wirt's Leg. <!-- tags.h Sellable; ground_tags.cpp ReadEntry -->

| Difficulty | Your level | Sells for at least | Tag |
|---|---|---|---|
| Normal | 1-4 | 1,000 | price in thousands, like $3k |
| Normal | 5-9 | 3,000 | price in thousands |
| Normal | 10-19 | 5,000 | price in thousands |
| Normal | 20-29 | 10,000 | price in thousands |
| Normal | 30-59 | 10,000 | gray ($), orange $ from 20,000 |
| Normal | 60+ | 20,000 | orange $ |
| Nightmare | under 60 | 10,000 | gray ($), orange $ from 20,000 |
| Nightmare | 60+ | 20,000 | orange $ |
| Hell | any | 25,000 | orange $ |
<!-- tags.h SellTag lines 49-60 (thresholds); docs/features/ground-tags.md table -->

### Vendor deals

In a shop, ($) before a magic item's name marks a good item to craft: <!-- tags.h IsVendorDeal -->
- Body armor and shields: your level 80 or higher, price under 70,000, crafted affix level 75 or higher. Armor that returns damage to attackers is not marked. <!-- tags.h IsArmourDeal, IsVendorDeal -->
- Barbarian, Druid, Necromancer and Sorceress items, staves, wands, scepters and some claws and clubs: your level 50 or higher, crafted affix level 50 or higher, price under 30,000 (Normal), 50,000 (Nightmare) or 100,000 (Hell). <!-- tags.h IsCasterDeal, IsVendorDeal -->
