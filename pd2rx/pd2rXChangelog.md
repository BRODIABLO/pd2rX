# pd2rX changelog

Player-facing changes, newest first. Entries follow PD2R unless noted. A bot folds each pull request's
`pd2rx/changelog.d/` fragment into `## Unreleased` on merge; never edit this file by hand
(see `pd2rx/README.md`).

## Unreleased

#### Wiki

- The wiki has pages for Sorceress, Necromancer, Paladin, mercenary and item-only skills.
- The wiki has General Changes, Game Mechanics and Breakpoints pages.
- The wiki has the skill pages of the Amazon, Assassin, Barbarian and Druid, on the website and in game.
- The wiki has the Warlock: all 31 skills in three trees, with numbers, synergies and explanations.
- New pages: weapon and armor bases, item prefixes, suffixes and jewel affixes, runes and gems, new items.
- New World pages in the wiki: zones, maps, monsters, pinnacle bosses and mercenaries.
- The wiki has a Main Page, FAQ, Links, Credits, patch notes and a page for each feature only pd2rX has.
- The wiki's "Item Filtering" menu entry opens the Loot Filter page.
- Wiki properties that showed table codes now read as the game writes them, and recipe corrections show on the table rows.
- The in-game wiki shows a page's introduction, and a long name in its menu takes two lines.
- The wiki has Recipes, Crafting and Corruptions pages.
- The wiki can show pages the PD2 wiki does not have, including its own front page.
- In-game wiki: click a Contents entry to jump to it, and the menu opens one group at a time.
- A wiki section whose numbers a PD2R update changed now says "explanation being checked" until it is reread.
- The Druid page again gives Molten Boulder's explosion rule and Twister's range.

#### Monsters

- Diablo Clone is 20% larger, with black obsidian skin, glowing cracks and fiery fists.
- Mendeln’s double now wears a split crown and silver-trimmed robes in the paired fight.
- Lilith now has her own horned, winged model and a long black dress.
- The Shadow of Mendeln now wears spectral turquoise robes and a bone crown in maps.
- Mendeln now wears a bone crown, ivory armor and crimson robes in the Rathma encounter.

#### Changes

- A unique or set item your Holy Grail misses now chimes when it drops.
- The wiki has pages for every unique item and set, on the website and in game.
- The map "at Level" line counts preset monsters and minion parties right, so some values change.
- Blade Shield now gives a quarter of your life and mana stolen per hit, as in Project Diablo 2, instead of all of it.
- A map's Experience line now counts density and rarity by that map's own monster packs.

#### Bug Fixes

- Wiki: "Item Filtering" on the Main Page now opens the Loot Filter page.
- Mephisto's three council members now stand near him, as in Project Diablo 2.
- An ethereal weapon or armor that corrupts into a random rare stays ethereal.
- Skill cooldowns no longer block casting in town, except for Werewolf, Werebear and Vampire Form.
- Items that refill their charges no longer print the end of that line twice.

#### Skills

- The Iron Golem's item always returns to your inventory, also when the golem or you die.
- Decrepify no longer affects Mephisto, Diablo, Baal and the other prime evils, and Life Tap no longer affects six map bosses, as in PD2.
- You can cast Teleport, Hurricane and Armageddon in town.
- Twister, Tornado and Shock Wave can now deal critical and deadly strikes, and missiles roll them on each hit as in PD2.

#### Stash

- Ctrl + Shift + left click sends an item to the Cube. This was Ctrl + Shift + right click.
- Shift + right click the Horadric Cube to empty it into your backpack.
- Shift + right click a rune, gem, skull or small rejuvenation stack in the stash tabs to upgrade it.

#### Items

- A rejuvenation potion restores at most 2000 life and 2000 mana, as in PD2.

## 0.11.0-alpha.pd2rx (2026-12-31)

#### Bug Fixes

- MapSense labels, lines and markers no longer draw over open panels such as the Waypoint panel.
- Cold potions are blue and lightning potions yellow in hand, on the ground and when thrown.
- Split Throw: returning weapons no longer fly to the wrong player in multiplayer.
- The Invader Necromancer's skeletons carry weapons in HD and are bone white in Legacy.
- An unidentified item's tooltip stays right after a very fast Shift + click with a Puzzlebox.
- Split Throw weapons fly straight back instead of first sliding out of your hand.
- A player who leaves with Split Throw weapons in the air no longer stops the host's game.
- Very low Faster Hit Recovery, as on some maps, no longer crashes the game when you are hit: a map can no longer lower your faster hit recovery below -25 in total.
- Mercenary belts now also work for guests in a TCP/IP game; every player needs this version.
- Automatic pickup fills a stack to 50 and puts the rest in a new inventory slot.
- The stash page grid no longer stops the game when graphics memory runs out.
- Revives and summons with no room beside you when you join now appear once there is a free spot.
- The map is revealed again right after Recreate Game.
- Clicking a stored Vial of Lightsong or Lilith's Mirror no longer crashes the game.
- Hitting a monster with Rabies no longer stops the game with an error.
- Chilling Armor's ice shard is visible again: it falls on the enemy that shot you.
- Unique maps are no longer Chronicle items: no Chronicle tooltip line, discovery or count. A unique map you already own keeps the line and can still show one discovery message.
- A rolled Tier 4 map dropped on a stored one is no longer merged into it and lost.
- Controller: LB + A splits the held stack again instead of switching the menu tab.
- Controller: LB + LT / RT in the Shared stash turns the page again instead of switching the stash tab.
- Socketing one rune or gem from a held stack sends the rest to its stash tab again.
- Typing an item's name in the stash Search no longer stops the game with an assertion.
- Beacons of Hope drop from Hell Baal again when the shared stash has many pages.
- With a controller, the Compendium stash no longer covers the inventory's first column and part of the equipment.
- The optional LAN relay that verifies who a TCP/IP guest is works again on D2RLoader 1.4.2.
- A Shadow Warrior or Shadow Master that casts Blade Sentinel no longer stops the game with an error popup.
- The Void Beast in Rathma's third arena, and two map bosses, no longer stop the game when they summon.
- Floating Damage can show a number for Crushing Blows from normal hits, not only from Smite.
- The loot filter works again on D2RLoader 1.4.2, together with MapSense.
- Valkyries and Decoys no longer stop the game while they fight.
- Circlets, coronets, tiaras and diadems can no longer be crafted, as in PD2.
- Entering Rathma's arena no longer raises an error popup.
- Raise Skeleton Archer no longer crashes the game.
- Aura Enchanted bosses with Holy Fire or Holy Shock, and monster Hydras that end, no longer stop the game.
- The stash shows an item's tooltip again when you hover an empty gem, rune, material, map or bossing cell on D2RLoader 1.4.2.
- The Cube now refuses more of what PD2 refuses, like a Demonic Cube on a corrupted item.
- Mirrored items cannot be corrupted by right-clicking a Worldstone Shard.
- Item skills that trigger on casting or on block work on D2RLoader 1.4.2.
- Arrows, bolts and throwing weapons never run out again, and weapons and armor wear at half rate again.
- Every character carries up to 5,000,000 gold again on D2RLoader 1.4.2, and stash transfers and identifying at an NPC work with that much gold.
- Critical and deadly strike follow PD2's rules again on D2RLoader 1.4.2, in melee and at range.
- Belt and inventory potions work again during Whirlwind and similar skills.
- Weapon racks and armor stands also roll a fresh base each game on D2RLoader 1.4.2.
- The Skeleton Key opens locked chests and doors again without using up a key.
- Custom skills and missiles work on D2RLoader 1.4.2.
- Map bosses, uber bosses, wild Imps and other monsters with custom AI fight the PD2 way on D2RLoader 1.4.2. Blade Sentinel hits at both ends of its path again.
- Monsters killed by Sacrifice explode again on D2RLoader 1.4.2.
- Map portals, Zhar's portals, event altars, Temple chests and shared waypoints work again.
- PD2's chance to hit, the defense of running players and Holy Sword's parry work again on D2RLoader 1.4.2.
- The MapSense map-seed picker works again on D2RLoader 1.4.2.
- An aura on the left skill slot works on D2RLoader 1.4.2, beside the aura on the right slot.
- Pressing Swap Weapons while you attack or cast swaps weapons when the animation ends again on D2RLoader 1.4.2.
- The Death Summary shows hits and burning again on D2RLoader 1.4.2.
- The corruption tooltip always warns when an item's socketed gems, runes or jewels can be lost.
- The stash no longer shows sample tab names such as "TEST" or "Rare"; your own names stay.
- MapSense map labels no longer draw over the Compendium.
- Split and Double Throw throw the right weapons with wind streaks, Double Throw's ricochets fly from monster to monster, and thrown axes and knives are bigger.
- Cast Triggers procs fire again on D2RLoader 1.4.1 (Cast Triggers 1.2.1).
- Gem and rune tooltips put each category on its own line, with a gold bar under its stat.
- The tower explosion on the character creation screen no longer shows grid lines at 720p.
- Moonlit Cathedral sky and fire play in step again, at half the memory; save and exit pauses briefly.
- Moonlit Cathedral ravens now fly at every screen resolution, not only 4K.
- Tyrael hires Ascendants as soon as you reach the Pandemonium Fortress, not only after Diablo.
- Options > Gameplay no longer lists the dead Controller QOL Updates rows.
- Belt potions now work during Whirlwind and other uninterruptable skills.
- Save and exit no longer pauses to reload the Moonlit Cathedral scene; it now loads only when you open character creation.
- Throwing fire, gas and cold potions no longer stops the game with an assertion.
- Bosses such as Zhar the Mad no longer crash the game with a Skills.cpp assertion when they cast their auras.
- A poisoned mercenary in town now stays at 1 life and no longer breaks leaving town for the next area.
- Casting Teleport no longer stops the game with a sprite assertion.
- Revive Overhaul and Rack Randomizer now both install together at startup.
- Mercenaries no longer die in town from poison or other lingering damage.
- Fists of Fire's meteor no longer crashes the game when it lands.
- The Ashen Plains boss and the dark Djinn boss no longer crash the game when they cast their bolt (#2)
- Crushing blow takes a thirtieth of a map boss's life (a forty-fifth at range), as in PD2 (#238)
- Fists of Fire and Blades of Ice charge effects, and Claws of Thunder's charge-3 bolts, no longer crash the game.
- Hovering Shadow Master or Shadow Warrior in the skill tree or skill picker no longer crashes the game: their tooltip line for the bonus per level has its text again.

#### Skills

- Summons splash at your splash tier: weaker at first, growing with your character.
- New Previews button on the skill tree: browse every class's skills and watch the first clips.
- Fire Ball, Frozen Orb and Blizzard previews re-recorded: zombies now die to the casts.
- Skill previews for every active Sorceress skill.
- Many skills have new effects, such as Volcano, Blizzard and Whirlwind.
- Lesser Hydra is smaller than Hydra, so you can tell them apart.
- Summon Grizzly's bear is visible as soon as you cast it.
- Most summons, traps and walls start acting up to 0.8 seconds later.
- Cloak of Shadows no longer darkens the screen.
- Melee splash now grows with your splash tier: every character starts at 20% damage, radius 1.
- Killing Corpsefire now raises every splash tier 0 player in the Den of Evil to tier 1.
- With the Ragdoll Physics mod, Apocalypse, Fissure and other big skills throw their kills into the air.
- Revives no longer expire: they stay until killed.
- Your revives come back with you when you leave a game and join the next one.
- Elite revives come back as elites: same mods, and an Aura Enchanted one keeps its aura.
- Revive can raise superuniques such as Lord De Seis; act bosses still cannot be revived.
- Hovering Raise Skeleton or Dopplezon no longer crashes the game.
- Revive now raises Champions and Uniques with their modifiers and auras, and revives follow you closely.
- Shadow Master stays in melee and keeps its target instead of fleeing or picking a new one.
- Blaze gives Phasing while active, as in PD2 Season 14: walk through monsters.

#### Changes

- Corruption no longer rolls the weakest common bonuses; the other common ones roll more often.
- A map opened on the Harrogath waypoint now puts its portal beside it, so a click enters the map.
- A fortified map opened from an old stack keeps its fortification.
- The Cube shortcuts leave a stack where it is when you have no Horadric Cube.
- Map orb tooltips now say who sells them, which maps they take and how to infuse them.
- Shared stash page names and colors are now kept above page 512, up to page 993.
- A Death Sentry could stop the game with an error; it no longer does.
- Ctrl + Shift + click on a stash search result no longer sends a hidden potion to the merc belt.
- With a controller, a Materials tab slot keeps focus after a take or put: A works again at once.
- pd2rX has its own loot filter, with the same profiles. The volume sliders now affect drop sounds once.
- Character selection has a Play button under your character.
- The Horadric Cube and Sacrifice Altar have new carved cathedral panels.
- The Compendium's item cards take a quarter of the disk space they did.
- Dead Skeleton Archers fall down in HD instead of standing where they died.
- Halls of Torture maps now estimate their experience at your level.
- The character creation cathedral takes about half the disk space, with its sky and fire still animated.
- Auto Interact now opens searchable corpses such as Dead Rogues by default.
- Worldstone Shard: white boots, gloves and belts now show 50% nothing instead of sockets.
- Most tier 1 to 3 maps now estimate their experience at your level, such as ~1.2x at Level 98.
- Fire hits, such as Fireball's, play D2R's own sounds again.
- Leap and Leap Attack now stomp on every landing.
- The Experience line of a map now gives rarity rolls more weight and density rolls less.
- The Chronicle now matches the Dark Cathedral look, and its filter dropdown is no longer broken.
- Your mercenary now says thanks when a potion from its belt heals it.
- An automatic pickup no longer puts an empty charged skill back over Attack.
- Clicks on the stash search results no longer act on the cell behind the list.
- Map Gheed: Refresh Stock no longer replaces his uniques or takes gold.
- Stash grid page numbers are larger above 1440p, such as at 4K.
- Very low Faster Cast Rate, as from Decrepify, no longer crashes the game when a cast starts.
- Compendium: a Grail history that cannot be read now says so, not zero progress.
- New D2Pack skill, hit and menu sounds; the Colossal Madawc's storm plays Eye of Zeus.
- The Sacrifice Altar panel now matches the Dark Cathedral look.
- Arrows, Meteor, Blade Fury and several other skills have new sounds from Enhanced Effects.
- Many more monster, bow, crossbow and Necromancer sounds (The Sounds of Variation by WyRuZzaH).
- Six area ambiences (D2Pack) and the Act 5 town music now play BKVince's versions.
- Item notes fix the craft level on maces, hammers and clubs, tab names and skill totals.
- Character Create's extra fog layer is gone, and opening Options after it no longer crashes.
- [GRAIL] no longer marks every unique and set item when the Grail record cannot be read.
- Ctrl + Shift + left click on a potion now does nothing while you have no living mercenary, instead of dropping it.
- Map rolls that are dangerous for your character now show in red or purple.
- Holy Sword now makes your two-handed sword glow white.
- New death voices for the Amazon, Assassin, Barbarian, Druid, Necromancer, Paladin and Sorceress, new hurt voices for the Amazon, Assassin, Druid, Necromancer and Sorceress, and new blade hit, block and large one-handed swing sounds, from BKVince Enhanced Effects.
- Map Gheed now keeps his unique items for the whole game instead of losing them after a town trip.
- Stash page grid: every page number shows, titles are readable, and held items stay clear.
- Holy Grail: a Unique or Set left on the ground still counts after you leave the area and return.
- A plugin window over the stash page grid now gets your clicks, not the page under it.
- Stash Page Grid: the scroll bar is crimson at 720p too, and other windows show above the grid.
- MapSense leaves light beams and map icons for drops to the loot filter, and its typing bug is fixed.
- The stash page grid now shows its art and page colors.
- Highlighted items now color their own stat line orange instead of adding a tooltip line.
- Hold Whirlwind to steer it with the cursor or the movement stick; it costs mana while it spins.
- Right-click a Puzzlebox, Puzzlepiece or Larzuk's Malus, then click an item to add sockets.
- Right-click a craft infusion, then click a magic or rare item to craft it without the Cube.
- Right-click a Demonic Cube to reroll a unique or set item. Upgraded items now keep their bonuses.
- Controller: the D-pad now reaches the item cards on Uniques, Sets and Runewords.
- Item tooltips now highlight top rolls and jewels worth keeping, without holding a key.
- Controller: no more stray Shared page turns after a second RB tap or a lost LB release.
- Tier 4 maps can now be heroic, corrupted or take an ear, and a stack of them opens just one map.
- The console's stash commands are now refused while the pause menu is up, which avoids a crash.
- Ctrl+click with a full backpack now adds a map, material or Bossing item to its stack.
- New maps with a large attack speed, cast speed or defense penalty no longer turn it into a bonus.
- The Skill Previews window now shows a clip for each active skill of the Amazon, Necromancer, Paladin, Barbarian, Druid, Assassin and Warlock, so all eight classes are covered.
- The Chilling Armor preview shows its ice shards falling on the archers that shoot you.
- A right-clicked shard, orb or other material now turns the mouse cursor into the identify cursor and shows its icon beside it.
- After Duriel, Meshif sails you east right away; no need to see Jerhyn first.
- Each zone now has its own fixed darkness, storm and sound level that build toward the end of its act, in place of the day and night cycle, and storms no longer hurt you.
- Right-click a map orb and click a map to use it without the Horadric Cube; Shift + click keeps the orb ready.
- Right-click an Orb of Fortification or a Catalyst Shard, then click a map to use it without the Cube.
- Item Notes on white items: runewords that fit, socket recipe and good bases to corrupt.
- Runes, keys, organs, essences, boss materials, uber keys and special Cube materials now explain recipes, drops, rewards and odds.
- Maps: dangerous rolls show in red or purple, with boss damage and experience lines (Item Notes).
- One rune from Eld to Ber and a key in the Horadric Cube now give the rune below (3 of it from Eld to Pul), though a stack big enough to upgrade still upgrades.
- Gheed on a map now sells his unique items even if you opened his shop or gamble window in town earlier in the same game.
- Auto Pickup, which stays off until you turn it on, now picks up items, potions and gold through D2RLoader itself. For now, a stack that fits only in part becomes a second stack instead of filling the first one.
- Maps tab with a controller: LB/RB pick the map, LB + LT/RT turn the page, the D-pad reaches every cell and shows its tooltip.
- Shift+D or Deposit Materials also stores maps and boss entry items.
- Picking the current choice again in the Item Notes or Loot Filter dropdown no longer stops the game.
- Material, rune and Worldstone Shard descriptions colour their labels and values so they are easier to read.
- Item and map notes are easier to read: labels in gold, values in white, hints in grey, and boss damage types in the colours of the Immunities line.
- Maps can be magic again, as in PD2: they drop and craft with one prefix and one suffix.
- TCP/IP guests now get their revives back when they join a game again.
- As a TCP/IP guest, chests, rocks and weapon and armor racks now open as you walk near them, as they do for the host.
- TCP/IP guests now see set, unique and rare item names in the stash Search, as in single player.
- TCP/IP guests now get their summons and bound demons back when they join a game again, on any host.
- The Hellforge breaks in one click once Hephasto is dead: no soulstone or hammer needed.
- If you edited `d2rloader.toml`, pd2rX now adds the settings it needs at game start, keeps your values and a backup, and asks you to restart once.
- In a TCP/IP game on D2RLoader 1.4.2, the host respects a guest's inventory lock again, and gems or runes a guest takes from a stash tab join the stacks they carry.
- In a TCP/IP game, a joined player can now take from and store in the Maps and Bossing slots, and sees their counts.
- LB + RB + A on a stack on the Maps page or in the Bossing block now sends it to the Cube.
- Map labels now show in Act 5 and on every endgame map with exits.
- Nova, Frost Nova and Chain Lightning from items work as designed again.
- A Deposit Materials button left of your gold moves gems, runes and materials to the stash.
- Controller LB + RB + A on a stack tab puts one stack of up to 50 in the Cube, not single items.
- TCP/IP guests: stash to Cube moves need no free backpack space or open padlock.
- Shift + right click on a stack fills a nearly full stack tab; what does not fit stays with you.
- A TCP/IP guest can now split a stack with a controller, and split maps and other special stacks with Ctrl+click, as the host does.
- Touch the frozen Anya to thaw her; no potion from Malah is needed.
- Raise Skeleton and Raise Skeletal Mage work without a corpse again, and your summons and bound demons come back when you rejoin; pd2rX now does this itself instead of the Bind And Summon plugin.
- Baal's waves again arrive 5 seconds after his taunt, as in PD2, instead of 10.
- Raise your melee splash tier in the Horadric Cube with runes, jewels and perfect gems (T2 to T9).
- The Advanced Stats panel shows your Splash Tier, its damage and your total splash radius.
- The mercenary panel now shows your mercenary's splash tier, damage and radius.
- The Character screen stat buttons now hide when you have no stat points to spend.
- Alkor takes the Jade Figurine directly; Meshif is no longer needed for the Golden Bird.
- Cube the Beacon of Hope with Amazon Tokens to unlock the Amazon Soul and upgrade her through Tier 10. The Beacon now works like a charm: keep it in your inventory's lower four rows to summon her.
- The Shared stash now goes up to 993 pages, the most D2RLoader allows.
- The Compendium stash with Holy Grail tracking and Engraved Bronze frames is now the default UI.
- Refresh inventory, stash and vendor panels with dark stone and engraved bronze frames.
- Monster deaths are bloodier, with louder death sounds (Diablood by anwjrzlffj).
- Grow regular monster groups and add more elite packs in selected campaign areas.
- Reveal maps and see markers with MapSense, and activate waypoints by walking near them.
- Characters at levels 20 to 24 get PD2's experience for killing higher-level monsters: full experience up to 2 levels above, three quarters from 3 levels above, and about 5% from 9 levels above (10 at levels 23 and 24).

#### Interface

- Character selection now shows the moonlit cathedral in every act.
- Tooltips and ground item labels are darker, the experience bar is redrawn, and lootable objects show a blue flame.
- Inventory and stash hotkeys are back to PD2R's; the Cube still fills from the bottom-right.
- Character selection now uses Compendium artwork and a gold frame around the selected hero.
- Shadow Inspect (key 9) now shows the Shadow's life, defense and resistances under its gear.
- Item counts use the Exocet font and hide at 1; Ctrl + click on a skill spends several points (set in skillpoints.txt).
- A Swap Weapons press made during an attack is queued and swaps when the animation ends.
- New hotkeys: Ctrl + right click identifies, Ctrl + Shift + right click drops, Alt + right click sends to the Cube, Shift + right click no longer stashes; the Cube fills from the bottom-right and Ctrl + click moves an equipped item into an open Cube.

#### Fixes

- Opening Options after visiting character creation no longer crashes the game.
- Fixed a crash when casting Mind Blast.

#### Items

- Holy Grail: Softcore characters share finds, as do Hardcore ones; new finds show in yellow.
- The `$` sell tag now also shows in the tooltip of items you own, not only on the ground.
- Throwing potions have their own icon, so they no longer look like drinkable potions.
- Ctrl + right click identifies an item with your scroll or tome; it no longer drops items.
- Shift + left click no longer identifies.
- Ground items show sell value and missing Grail items are marked; shops mark cheap items to craft.
- Item tooltips now show skill totals, craft levels, boss advice and upgrade requirements.
- Rerolling an item with a Demonic Cube keeps its defense, durability, requirements, and alternate look.
- Item Notes: more tooltip lines on magic, rare and crafted items (hold Ctrl).
- Strong affixes roll more often and weak ones less often, inspired by PD2-S13-Crafters.
- New Corrupted Warlock's Ear: any Invader can drop it, and a map cubed with it gives its own bonuses.
- A stash holding a Warlock's Ear cannot be loaded by an older pd2rX build.
- Tier 1 to 3 maps drop at PD2's odds: most are white again instead of blue.
- Chests in terrorized Hell zones can now drop every rune, up to Zod.
- Uniques and set items that you buy or gamble now count for the Holy Grail.
- Right-click a Worldstone Shard, then click an item or map to corrupt it. The tooltip shows the odds.
- Progressive Affixes is no longer a separate plugin: pd2rX itself now sets PD2's affix counts.
- Pul to Zod runes no longer add a second light pillar over the loot filter's beam.
- Item tooltips show the item's cube upgrade recipe and its level above the gold separator.
- Arrows and bolts now show an icon before their name, and the map, rune, uber material and orb icons have a hand-drawn look.
- Maps, runes, uber materials, orbs, grimoires and shards now show an icon before their name.
- Every item with magic properties shows a gold separator line under its last white line.
- Tooltips have a new style: green gem slot labels, colored map tier, grey cube hints.
- Soul Shards now drop in unique maps, with better odds than any other map tier.
- 11 unique HD inventory icons are repainted, including Martyr, Hadriel's Hand and Sacred Totem.
- Soul Shards now drop from the mini-Ubers, Uber Tristram, Diablo Clone, Rathma and Lucion.
- 53 uniques now show their own HD inventory icon instead of their base item's picture.
- Some uniques and Natalya's Shadow can now drop with a rare alternate skin.
- Soul Shards now drop in tier 1 to 4 maps, and on completing a map.
- Hell monsters drop Soul Shards five times as often. Andariel, Duriel and Mephisto now drop them at 0.2% (0.3% in Terror Zones); Diablo and Baal are unchanged.
- Health and mana potions have brighter, easier-to-spot icons.
- Elite and exceptional bases drop a little more often; normal bases a little less.
- Soul Shards drop from Hell monsters, bosses and Desecrated Zones, rare and rarer for stronger foes.
- Pul to Zod runes have larger ground labels, so they are easier to pick up.
- Item names show Caleb icons; potions show an icon and tier, Superior items show sup.
- Lem and higher runes light up when they drop, and Vex to Zod say their name.
- Hell Baal now drops a Beacon of Hope while a player in the game has none, and a player who already has one cannot pick up another. A Beacon kept in the shared stash counts. Cube Soul Shards with the Beacon for 1-3 Soul Points each (up to 2037 points; a deposit that could pass that is refused), cube the Beacon alone at 200 points to forge a Class Token, and cube a token alone to change its class.
- New items: the Beacon of Hope, which holds Soul Points, and the Soul Shard (drops come later).
- Ammo, throwables (throwing potions included) and tomes count as one in the Cube; arrow and bolt swaps take two quivers, and recipes that take a throwing potion now use the whole potion stack.
- After you socket one rune or gem from a held stack, the rest now goes to its slot in your advanced stash tab, or to your inventory when that slot is full.
- Offline weapon racks and armor stands pick their item base with a fresh random roll each time.
- Clicking a held rune or gem stack onto a socketed item now puts one in the socket in one click; the rest goes to your inventory (the cursor or the ground when it is full). It no longer ends the game.
- Eligible weapons and armor now drop ethereal 7% of the time, up from 5%.

#### Quests

- Alkor gives the Potion of Life as soon as you hand in the Golden Bird.

#### User Interface

- Character selection now has a darker theme and a spinning pentagram beside your chosen hero.

#### Waypoints

- Offline characters share found waypoints: open a waypoint to use those your other characters found.

#### Shadow Master

- Press 9 to inspect the nearest Shadow's gear on a paper doll, in single player and for a TCP/IP joiner.

#### Controller

- Controller QOL Updates is no longer bundled: its pad shortcuts and aim cursor are gone.

#### Graphics

- The UI takes the Dark Cathedral art: iron frames, crimson-lit buttons and a Cathedral Devil.
- The Moonlit Cathedral character screen uses 2.2 GB less memory; its fire and sky keep full detail.
- Amazon uses the original javelin, spear and bow stances and bow shot again; her custom run stays.
- Idle look-arounds removed: Amazon in the field and town, four classes on character select.
- Four classes get new faces, three get updated animations, and all four get better helmet fit.
- The Necromancer has a new face, fitted helmets and smoother starts and stops when running.
- Arrows are longer and thicker in HD, so they are easier to see in flight.

#### UI

- Confirmation boxes show the demon art, with no extra plugin needed.

#### Quality of Life

- Shift+D or the Deposit Materials button also stores gold, map materials, boss items and Cube contents.
- Auto Interact opens chests, rocks and racks within 4 yards while you walk or run.
- Left-click buying at vendors no longer asks for a Yes/No confirmation.

#### Plugins

- Auto Pickup now ships with pd2rX: press Ctrl+P to pick items; nearby chests and racks open by themselves.

#### Character Creation

- Choose your hero by the fire at Moonlit Cathedral as clouds drift across the night sky.

#### Install

- pd2rX now needs D2RLoader 1.4.2-beta. Update D2RLoader before you play.
- Install and update pd2rX with the pd2rX launcher; there is no archive to download.

#### Compendium

- Low-end Compendium cards for the 52 uniques with new HD icons keep their low-end frame.
- Compendium cards for the 52 uniques with new HD icons now show those icons.

#### Features

- Ctrl + Shift + left click a healing or rejuvenation potion to send it to your mercenary's belt.
- Your mercenary has a potion belt and drinks from it: open it from the mercenary panel.
- TCP/IP guests keep their /set-home, cosmetics, kill statistics and time played without any setup.
- The Maps tab no longer stops at 50 of one map: only the space in its tier limits it.
- New Maps tab: pick a map in the top row and see every stored copy in its own cell, framed by its quality, then take out the exact one.
- The new Maps tab needs the same pd2rX build on the host and every guest.
- A stack of white maps gives one map a click, also with Ctrl+click and Shift+right click.
- Shift+right click takes any single map out of the Maps tab too, for the host and a TCP/IP guest, also several times in a row.
- Damage numbers pop up over the monsters you hit, colored by damage type. Guests in your game see them too.
- Poison, bleed and burning show one running total beside the monster.
- In TCP/IP games, Shared Waypoints works, and each guest gets only their own discoveries.
- Stash Page Grid replaces Pyre Stash Search: page grid, notes and search with item previews.
- 4Spartah's D2R Ragdoll Physics now comes with pd2rX, so Ragdoll Launch works without a separate download. If you installed it from Nexus before, delete d2r-ragdoll.dll from the game's d2rloader\plugins folder, and move your d2r-ragdoll.toml from the game's d2rloader\config folder to mods\pd2rX\d2rloader\config to keep your settings.
- MapSense now marks drops with light beams and pop-up text on the map.

#### Atmosphere

- Darker nights: storms, lightning and thunder roll in after dark, and glowing monsters light the way.

#### Monsters

- Campaign and map monsters move faster, react sooner and notice you from further away.
- Several monster families attack or close in more often, and act bosses react sooner.
- Random uniques roll Aura Enchanted and Multiple Shots more often.
- Random uniques roll Mana Burn, Teleport and Spectral Hit less often.
- Many map bosses, Uber Izual and the Light Ascendant hireling have new looks.
