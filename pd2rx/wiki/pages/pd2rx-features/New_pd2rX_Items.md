# New pd2rX Items

Every item here is in pd2rX and not in Project Diablo 2. A range like 10-20 is a random roll. "Adds 1-75 damage" is a damage range.

<!-- Test rule and pairs: FACTS-New_pd2rX_Items.md "Rule for a test". Left off: items with no source. Mark per section: "added by: pd2rX" or "added by: PD2R" (D2R rows PD2R keeps). -->
## Souls

[[Soul Shards and Beacon]]

<!-- added by: pd2rX -->
- **Beacon of Hope** - a charm that stores Soul Points and summons Souls. Hell Baal drops one per kill, when a player in the game has none. <!-- uniqueitems "Beacon of Hope" code boh; plugin/common/beacon.h ShouldDrop; plugin/core-events/ubers/beacon_drop.cpp -->
- **Soul Shard** - cube 1 to 20 with the Beacon for Soul Points. Monsters in Hell and in maps can drop it, and so can pinnacle bosses. Terror Zones in Hell count too. <!-- misc sfg; cubemain "pd2rX Beacon - Deposit N Soul Shards"; treasureclassex "Soul Gate"/"Soul Pay"; plugin/common/soul_shard_drop.h Category (Hell only) -->
- **Amazon Token** - cube it with the Beacon to unlock or raise the Amazon Soul. Cube the Beacon alone to make one for 200 Soul Points. <!-- cubemain "Unlock the Amazon Soul (Tier 1)", "Upgrade the Amazon Soul to Tier N", "pd2rX Beacon - Forge Amazon Token" (pd2rx-soul-points -200) -->
- **Sorceress Token** - a class token with no use yet. Cube the Amazon Token alone to get it. <!-- cubemain "pd2rX Beacon - Cycle ..." input ft1 output ft2; no other recipe takes ft2 -->
- **Necromancer Token** - a class token with no use yet. Cube the Sorceress Token alone to get it. <!-- cubemain "pd2rX Beacon - Cycle ..." input ft2 output ft3; no other recipe takes ft3 -->
- **Paladin Token** - a class token with no use yet. Cube the Necromancer Token alone to get it. <!-- cubemain "pd2rX Beacon - Cycle ..." input ft3 output ft4; no other recipe takes ft4 -->
- **Barbarian Token** - a class token with no use yet. Cube the Paladin Token alone to get it. <!-- cubemain "pd2rX Beacon - Cycle ..." input ft4 output ft5; no other recipe takes ft5 -->
- **Druid Token** - a class token with no use yet. Cube the Barbarian Token alone to get it. <!-- cubemain "pd2rX Beacon - Cycle ..." input ft5 output ft6; no other recipe takes ft6 -->
- **Assassin Token** - a class token with no use yet. Cube the Druid Token alone to get it. <!-- cubemain "pd2rX Beacon - Cycle ..." input ft6 output ft7; no other recipe takes ft7 -->

## Map items

[[pd2rX Maps]]

<!-- added by: pd2rX -->
- **Corrupted Warlock's Ear** - cube it with a magic or rare map of Tier 1 to 4. The map gets +10 monster rarity and a 50% higher chance of extra item drops. Its monsters deal 8% of their physical damage again as magic damage. Players get -10% attack and cast speed. A map takes one ear. A dying Invader has a 1 in 8 chance to drop this ear instead of its own class ear. <!-- misc ivew; cubemain "map + ear warlock" mod 1-5; strings MapGlobDropBonus, MapPhysExtraMag; docs/features/map-recipes.md "Class ear + map"; plugin/common/invader_ear.h WarlockOdds 8 -->

## Grimoires

<!-- added by: PD2R. armor.txt wa1-waf (code, levelreq, gemsockets, spawnable 1, vendor Min cells empty); itemtypes grim: Class war, MaxSockets1-3; gamble.txt has none; armor auto treasure classes -->
Off-hand items only the Warlock can use. They drop like other armor. No vendor sells them.

[[Armor Bases]]

| Grimoire | Required level | Most sockets |
|---|---|---|
| Old Book | 3 | 2 |
| Tome | 6 | 2 |
| Codex | 12 | 2 |
| Compendium | 15 | 2 |
| Grimoire | 18 | 2 |
| Burnt Text | 24 | 3 |
| Dark Tome | 29 | 3 |
| Dark Codex | 33 | 3 |
| Possessed Compendium | 36 | 3 |
| Possessed Grimoire | 40 | 3 |
| Forgotten Volume | 44 | 3 |
| Occult Tome | 49 | 3 |
| Occult Codex | 50 | 3 |
| Blasphemous Compendium | 60 | 3 |
| Blasphemous Grimoire | 65 | 3 |

## Unique items

<!-- added by: PD2R. uniqueitems.txt rows by index: code, lvl req, prop/par/min/max; spawnable 1. skilltab-war and magdam-rand are vanilla 3.4 propertygroups.txt rows, not properties.txt rows: PickMode 1; skilltab-war one entry skilltab ParMin 21 ParMax 23 ModMin 1 ModMax 1; magdam-rand entries extra-mag 3-5, dmg% 20-40, extra-fire/cold/ltng/pois 3-5, each Chance 1. PickMode 1 = as many entries as the item min-max, by weight, without repeats: Iblis-Engine PR 338 (third-party engine), Blizzard forum thread 173481 (weighted picks) -->
Each one drops as a unique version of its base item. The level shown is the level you need.

[[All Unique Weapons]] - [[All Unique Non-Weapons]]

- **Ars Al'Diabolos** (Blasphemous Grimoire, level 80) - +2 to Chaos skills; 15% chance to cast level 1 Terror when struck; +25% Faster Cast Rate; +170-200% Enhanced Defense; +15-25% Fire skill damage; +5-10 Light Radius; +5-10 Mana per kill; +20-30% Fire Resistance; +1-3 to Apocalypse. <!-- uniqueitems "Ars Al'Diablolos" -->
- **Ars Tor'Baalos** (Blasphemous Compendium, level 73) - +2 to Demon skills; 15% chance to cast level 1 Decrepify when struck; +2-3 to Demonic Mastery; +2-4 to Blood Boil; +2-3 to Engorge; +2-3 to Consume; +120-150% Enhanced Defense; +1.5 Life per character level; Physical damage taken reduced by 5-10%. <!-- uniqueitems "Ars Tor'Baalos" -->
- **Ars Dul'Mephistos** (Occult Tome, level 78) - +2 to Warlock skills; 15% chance to cast level 28 Blizzard when struck; +20-30% Faster Cast Rate; +30% Faster Hit Recovery; +70-115% Enhanced Damage; +50-70% Attack Rating; +140-170% Enhanced Defense; Lowers enemy Magic resistance by 10-20%; 10-25% Magic Find. <!-- uniqueitems "Ars Dul'Mephistos" -->
- **Measured Wrath** (Burnt Text, level 52) - +1 to Warlock skills; 5% chance to cast level 25 Ring of Fire when struck; +25% Faster Cast Rate; +130-180% Enhanced Defense; +1-3 to Summon Tainted; +1-3 to Ring of Fire; +1-3 to Flame Wave; +10-20 Vitality; +3-5 Life per kill; +20-30 all resistances. <!-- uniqueitems "Measured Wrath" -->
- **Dreadfang** (Legend Sword, level 61) - 33% chance to cast level 3 Amplify Damage on striking; +33% Attack Speed; +133-166% Enhanced Damage; 3-6% mana stolen per hit; 33% Deadly Strike; +3 to Mirrored Blades; +33% Attack Rating; Requirements -33%; Melee attacks deal splash damage. <!-- uniqueitems "Dreadfang" -->
- **Wraithstep** (Mirrored Boots, level 67) - +1 to one Warlock skill tab, picked at random: Demon, Eldritch or Chaos skills; +30% Faster Run/Walk; +20% Faster Hit Recovery; +40-60 Defense; +10-15 Dexterity; +10-15 Energy. <!-- uniqueitems "Wraithstep" -->
- **Bloodpact Shard** (Mithril Point, level 67) - +1 to all skills; +30% Faster Cast Rate; +10-15% Life; +2-3 to Blood Oath; +2-3 to Blood Boil; +1-3 to Bind Demon; 20-35% Magic Find; Slows target by 25%. <!-- uniqueitems "Bloodpact Shard" -->
- **Sling** (Ring, level 50) - +1 to Town Portal, for any class; +10% Faster Cast Rate; Lowers enemy Magic resistance by 3-5%; +10-15 Energy; Slows target by 15%; 10-20% Magic Find. <!-- uniqueitems "Sling" -->
- **Opalvein** (Ring, level 50) - 2% chance to cast level 15 Flame Wave on attack; one of these, picked at random: +3-5% Magic, Fire, Cold, Lightning or Poison skill damage, or +20-40% Enhanced Damage; +10% Faster Cast Rate; +6-8 all resistances; +1-3 Life per kill; +1-3 Mana per kill. <!-- uniqueitems "Opalvein" -->
- **Entropy Locket** (Amulet, level 54) - 4% chance to cast level 19 Miasma Chain on striking; +5-10% Magic skill damage; +5-10% Faster Cast Rate; +25-40% Lightning Resistance; +10-15% Mana; Magic damage taken reduced by 8-12. <!-- uniqueitems "Entropy Locket" -->
- **Gheed's Wager** (Troll Belt, level 71) - +10-20% Faster Cast Rate; +10-20% Faster Hit Recovery; +10-20% Faster Run/Walk; +90-150% Enhanced Defense; Lowers enemy Magic resistance by 3-7%; +5-15 all resistances; 44-75% extra gold. <!-- uniqueitems "Gheed's Wager" -->
- **Hellwarden's Will** (Death Mask, level 50) - +1 to all skills; Lowers enemy Fire resistance by 5-8%; Lowers enemy Magic resistance by 5-8%; +20% Faster Cast Rate; +20% Attack Speed; +150-215% Enhanced Defense; +4-6 Mana per kill. <!-- uniqueitems "Unique Warlock Helm" -->

## Set items

<!-- added by: PD2R. setitems.txt and sets.txt; spawnable 1; add func 2: aprop1 counts from 2 pieces worn, aprop2 from 3, aprop3 from 4, aprop4 from 5 -->
Each one drops as a set version of its base item. The level shown is the level you need.

[[All Set Items]]

### Bane's Garments

- **Bane's Oathmaker** (Kris, level 8) - +20% Faster Run/Walk; +1 maximum damage per character level. With 2 pieces of the set, also: +3 Mana per kill. With 3 pieces of the set, also: 30% Deadly Strike. <!-- setitems "Bane's Oathmaker" -->
- **Bane's Wraithskin** (Hard Leather Armor, level 8) - +50 Defense; +30% Magic Resistance. With 2 pieces of the set, also: +25% Faster Hit Recovery. With 3 pieces of the set, also: +8 Attack Rating per character level. <!-- setitems "Bane's Wraithskin" -->
- **Bane's Authority** (Light Belt, level 8) - +10% Faster Cast Rate; +20 Life. With 3 pieces of the set, also: +15 Energy. <!-- setitems "Bane's Authority" -->
- Set bonus with 2 pieces: +80% Enhanced Damage. <!-- sets "Bane's Garments" PCode2 -->
- Full set bonus: +1 to all skills; +15 Dexterity; +25% Faster Cast Rate; 40% Magic Find. <!-- sets "Bane's Garments" FCode1-8 -->

### Horazon's Splendor

- **Horazon's Countenance** (Demonhead, level 62) - +1% Attack Rating per character level; +1 to Warlock skills; +10-20 Strength; Magic damage taken reduced by 7-10. With 2 pieces of the set, also: +5% Life. With 4 pieces of the set, also: +15 Strength. <!-- setitems "Horazon's Countenance" -->
- **Horazon's Dominion** (Russet Armor, level 55) - +2 to Demon skills; +75-100% Enhanced Defense; +75-100 Mana; +15-25% Cold Resistance; +15-25% Fire Resistance; +15-25% Lightning Resistance. With 2 pieces of the set, also: +25% Poison Resistance. With 4 pieces of the set, also: +15 Vitality. <!-- setitems "Horazon's Dominion" -->
- **Horazon's Hold** (Demonhide Gloves, level 48) - 10% Crushing Blow; +95-150 Attack Rating; +10-15 Dexterity; Adds 140-270 fire damage; +30-40 Life. With 2 pieces of the set, also: +30% Attack Speed. With 3 pieces of the set, also: 7% mana stolen per hit. With 4 pieces of the set, also: 7% life stolen per hit. <!-- setitems "Horazon's Hold" -->
- **Horazon's Legacy** (Mirrored Boots, level 67) - +30% Faster Run/Walk; +10-15 Strength; +10-15 Dexterity; +20-30% Magic Resistance; Cannot be frozen; Requirements -30%. With 2 pieces of the set, also: +10% Faster Run/Walk. <!-- setitems "Horazon's Legacy" -->
- **Horazon's Secrets** (Occult Codex, level 57) - +2 to Eldritch skills; +30% Faster Hit Recovery; +20% chance to block; +20-30 Vitality; +30-50 Life. With 2 pieces of the set, also: Poison length reduced by 75%. With 3 pieces of the set, also: Lowers enemy Fire resistance by 15%. With 4 pieces of the set, also: +15 Energy. <!-- setitems "Horazon's Secrets" -->
- Set bonus with 2 pieces: +20 Dexterity. <!-- sets "Horazon's Splendor" PCode2 -->
- Set bonus with 3 pieces: +30 Energy. <!-- sets "Horazon's Splendor" PCode3 -->
- Set bonus with 4 pieces: +300 Defense. <!-- sets "Horazon's Splendor" PCode4 -->
- Full set bonus: +50 all resistances; +3 to Warlock skills; +350% Enhanced Damage; 100% Magic Find; +18 to Enchant Fire, for any class. <!-- sets "Horazon's Splendor" FCode1-8 -->

## Runewords

<!-- added by: PD2R. runes.txt complete 1, Rune1-6, itype1-6, T1Code/Param/Min/Max. PD2 has Authority and Void only as empty rows -->
Put the runes in the order shown. <!-- runes.txt Rune1-6 order -->

[[All Runewords]]

- **Authority** (Hel + Shael + Ral, in body armor) - 2% chance to cast level 10 Psychic Ward when struck; 10% chance to cast level 15 Miasma Chain on striking; +2 to Warlock skills; +40-60% Enhanced Damage. <!-- runes row "Runeword3" -->
- **Void** (Thul + Zod + Ist, in daggers) - +2 to all skills; +40% Faster Cast Rate; +10-15% Magic skill damage; +1-3 to Abyss, for any class; +8-12 to all attributes; Level 4 Decrepify (35 charges). <!-- runes row "Runeword157" -->
- **Mania** (Shael + Ko + Eld, in weapons) - 5% chance to cast level 1 Burst of Speed on striking; +10% Attack Speed; +180-200% Enhanced Damage; Level 1 Fanaticism aura when equipped. <!-- runes row "Runeword172" -->
- **Mosaic** (Mal + Gul + Amn, in claws) - +2 to Martial Arts skills; 50% chance a finisher keeps its charges; +20% Attack Speed; +200-250% Enhanced Damage; +8-15% Fire skill damage; +8-15% Cold skill damage; +8-15% Lightning skill damage. <!-- runes row "Runeword173" -->
- **Metamorphosis** (Io + Cham + Fal, in helms) - 100% chance to cast level 1 Mark of the Bear on striking; 100% chance to cast level 1 Mark of the Wolf on striking; +5 to Druid Shape Shifting skills; +50-80% Enhanced Defense; +10 all resistances; 25% Crushing Blow. <!-- runes row "Runeword174" -->
- **Ground** (Shael + Io + Ort, in helms) - +5% Life; +75-100% Enhanced Defense; +10-30% Lightning Resistance; 10-15% Lightning Absorb. <!-- runes row "Runeword175" -->
- **Temper** (Shael + Io + Ral, in helms) - +5% Life; +75-100% Enhanced Defense; +10-30% Fire Resistance; 10-15% Fire Absorb. <!-- runes row "Runeword176" -->
- **Hearth** (Shael + Io + Thul, in helms) - +5% Life; +75-100% Enhanced Defense; +10-30% Cold Resistance; 10-15% Cold Absorb; Cannot be frozen. <!-- runes row "Runeword177" -->
- **Cure** (Shael + Io + Tal, in helms) - +5% Life; +75-100% Enhanced Defense; +10-30% Poison Resistance; Poison length reduced by 50%; Level 1 Cleansing aura when equipped. <!-- runes row "Runeword178" -->
- **Bulwark** (Shael + Io + Sol, in helms) - +5% Life; +75-100% Enhanced Defense; Physical damage taken reduced by 10-15%; Replenish Life +30; 4-6% life stolen per hit. <!-- runes row "Runeword179" -->
- **Coven** (Ist + Ral + Io, in helms) - 5% chance to cast level 10 Sigil: Lethargy when struck; +1 to all skills; +20% Faster Cast Rate; +30-50% Enhanced Defense; 1-15% Magic Find; +1-5 Life per kill. <!-- runes row "Runeword180" -->
- **Vigilance** (Dol + Gul, in grimoires, shields, shrunken heads, Paladin shields) - 5% chance to cast level 10 Ring of Fire when struck; +10% Faster Run/Walk; +30% Faster Block Rate; +20-40 Life; +20-40 Mana; +25-35 all resistances; +75-100% Enhanced Defense. <!-- runes row "Runeword181" -->
- **Ritual** (Amn + Shael + Ohm, in daggers) - 13% chance to cast level 1 Sigil: Death when struck; +20% Attack Speed; +200-270% Enhanced Damage; +150-250% damage to demons; +200-260% Attack Rating; +3-5 Life per kill; Slain monsters rest in peace. <!-- runes row "Runeword182" -->

## Colossal Jewels

<!-- added by: PD2R. uniqueitems rows on cjw (lvl req 75); TCs "Uber Talic/Madawc/Korlic" = monstats colossal1-3 TreasureClass(H); those TCs: Picks 1, NoDrop 0 -->
Unique jewels, required level 75. The three Ancients of the Colossal Summit drop them in Hell. Each Ancient drops one of its two jewels. Talic drops the two Defender jewels of fire and poison, Madawc the two Guardian jewels, Korlic the two Protector jewels.

[[Charms|Charms & Jewels]]

- **Defender's Bile** - 1% chance to cast level 25 Spike Armor when struck; +5-10% Poison skill damage; Adds 95 poison damage over 1 second; Lowers enemy Poison resistance by 5-10%; +3-5% experience; 15-35% Magic Find; 25-50% extra gold. <!-- uniqueitems "Defender's Bile" -->
- **Guardian's Thunder** - 1% chance to cast level 25 Cyclone Armor when struck; +5-10% Lightning skill damage; Adds 1-75 lightning damage; Lowers enemy Lightning resistance by 5-10%; +3-5% experience; 15-35% Magic Find; 25-50% extra gold. <!-- uniqueitems "Guardian's Thunder" -->
- **Protector's Frost** - 1% chance to cast level 25 Cold Enchant when struck; +5-10% Cold skill damage; Adds 10-30 cold damage; Lowers enemy Cold resistance by 5-10%; +3-5% experience; 15-35% Magic Find; 25-50% extra gold. <!-- uniqueitems "Protector's Frost" -->
- **Defender's Fire** - 1% chance to cast level 25 Blaze when struck; +5-10% Fire skill damage; Adds 20-60 fire damage; Lowers enemy Fire resistance by 5-10%; +3-5% experience; 15-35% Magic Find; 25-50% extra gold. <!-- uniqueitems "Defender's Fire" -->
- **Protector's Stone** - 1% chance to cast level 15 Fade when struck; +30-50% Enhanced Damage; Adds 10-30 damage; Lowers enemy Physical resistance by 5-10%; +3-5% experience; 15-35% Magic Find; 25-50% extra gold. <!-- uniqueitems "Protector's Stone" -->
- **Guardian's Light** - 1% chance to cast level 25 Psychic Ward when struck; +5-10% Magic skill damage; Adds 15-35 magic damage; Lowers enemy Magic resistance by 5-10%; +3-5% experience; 15-35% Magic Find; 25-50% extra gold. <!-- uniqueitems "Guardian's Light" -->

## Ancient summon materials

<!-- added by: PD2R. misc ua1-ua5; TCs "Ancient Statue 1-5" under the Hell Desecrated treasure classes of andariel, duriel, mephisto, diablo, baalcrab; monstats TreasureClassDesecrated*(H) of the five act bosses; cubemain "1 Uber Ancient Summon Material from Act 1 ... -> Portal to Colossal Summit" (min diff 2, lvl=137) -->
Act bosses in a Terror Zone in Hell drop these. Each boss drops one of them far more often than the others. Cube all five in Hell to open a portal to the Colossal Summit.

[[Recipes]]

- **Talic's Anguish** - mostly from Andariel. <!-- TC "Ancient Statue 1" ua1 weight 18 of 20 -->
- **Korlic's Pain** - mostly from Duriel. <!-- TC "Ancient Statue 2" ua2 weight 18 of 20 -->
- **Madawc's Ire** - mostly from Mephisto. <!-- TC "Ancient Statue 3" ua3 weight 18 of 20 -->
- **Bul-Kathos' Nightmare** - mostly from Diablo. <!-- TC "Ancient Statue 4" ua4 weight 18 of 20 -->
- **Worusk's End** - mostly from Baal. <!-- TC "Ancient Statue 5" ua5 weight 18 of 20 -->

<!-- open, left off: Horazon's Dominion aprop5a red-dmg% 15 needs 6 pieces, the set has 5 (same in vanilla 3.4); a live check settles it -->
<!-- left off, no source: Worldstone shards xa1-xa5 (only TreasureClassHerald(H) reaches them; desecratedzones.json max_herald_tiers 0), Sunder charms and cs2 (TC "Sunder Charms" empty), um1-um6, Warlord's Glory, pd2rx_filler rows. Maps m01-m40 are PD2 maps under new codes -->