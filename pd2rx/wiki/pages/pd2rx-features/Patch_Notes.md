# Patch Notes

## 0.11.0-alpha.pd2rx
<!-- pd2rx/pd2rXChangelog.md at 9a2e63a7b. Rules below are checked in FACTS-Features.md (group named). Each bug-fix line names the commit that fixed it; its parent is the state before the fix. -->

### New features
- Compendium stash with Holy Grail tracking is now the default. Softcore characters share finds, and so do Hardcore ones. <!-- Compendium -->
- pd2rX has its own loot filter, with PD2R's profiles. High runes speak and light up when they drop. <!-- Loot filter -->
- MapSense reveals maps and shows markers. Walking near a waypoint activates it. <!-- MapSense -->
- Item notes: hold Ctrl for more lines on items and maps. Top rolls turn orange. <!-- Item notes -->
- Right-click a material, then click an item or map to use it without the Cube. See [[Right-click Crafting]]. <!-- Right-click crafting -->
- Maps tab: pick a map and see every stored copy, framed by quality. There is no 50-per-map limit. <!-- Maps tab; plugin/common/map_slots.h line 72: no limit but the tier's storage page; commit 6652e0323 -->
- Shared stash goes up to 993 pages. Stash Page Grid adds a page grid, notes and search. <!-- Shared stash -->
- Shift+D or Deposit Materials moves gems, runes, materials, maps, boss items and gold to the stash. <!-- Deposit -->
- Your mercenary has a potion belt. <!-- Mercenary -->
- Auto Pickup: press Ctrl+P. It is off until you set it up. Nearby chests, racks and corpses open by themselves. <!-- Automatic pickup -->
- Buying with left click no longer asks Yes or No. <!-- faster-buying -->
- Damage numbers, a running total for poison, bleed and burning, and a Death Summary. <!-- Damage numbers -->
- A Previews button at the top left of the skill tree shows skill previews for all eight classes. Some passive skills have no clip. <!-- Skill previews -->
- Offline characters share waypoints, per mode and difficulty. Quest-gated waypoints are not shared. <!-- Multiplayer: shared-waypoints -->

### Items and drops
- Strong affixes roll more often and weak ones less often. <!-- Affix weights -->
- Elite and exceptional bases drop a little more often. <!-- elite-drop-boost -->
- Corruption no longer rolls the weakest common bonuses. <!-- 2061 -->
- Eligible weapons and armor drop ethereal 7% of the time. <!-- ethereal-drop-chance -->
- One rune from Eld to Ber plus a key in the Cube gives the rune below. Eld to Pul give 3 of it. <!-- cubemain r02..r30 -->
- Tier 1 to 3 maps can be magic, with one prefix and one suffix, at PD2's drop odds. <!-- Magic maps -->
- Soul Shards drop from Hell monsters, bosses, Desecrated Zones, maps and pinnacle bosses. <!-- Soul Shards -->
- Hell Baal drops one Beacon of Hope per kill while a player in the game has none. Cube Soul Shards with it for Soul Points: N shards give N to 3N points. <!-- Beacon -->
- 200 Soul Points forge a Class Token. Tokens unlock the Amazon Soul, tiers 1 to 10. <!-- cubemain -->
- New Corrupted Warlock's Ear from Invaders. <!-- warlock-ear -->
- Some uniques and Natalya's Shadow can drop with a rare alternate skin. <!-- alt-skins -->
- Weapon racks and armor stands roll a fresh base each game (offline). <!-- rack-randomizer -->

### Skills and companions
- Melee splash grows with your splash tier. See [[Splash Tiers]]. <!-- splash_ladder.h -->
- Revives no longer expire. They come back when you rejoin. <!-- revive-permanent, 1115 -->
- Champions, uniques and superuniques can be revived with their mods and auras. Act bosses cannot. <!-- revive-overhaul -->
- Raise Skeleton and Raise Skeletal Mage work without a corpse. <!-- bind-and-summon -->
- Shadow Master stays in melee. Key 9 inspects your Shadow. <!-- shadow-master-no-flee, shadow-inspect -->
- Hold Whirlwind to steer it. It costs mana again while you spin. <!-- whirlwind-follows-cursor -->
- An aura on the left skill slot works beside the right one. <!-- left-click-auras -->
- Blaze gives Phasing while active, so you can walk through monsters. <!-- blaze_phasing.cpp; phasing.h -->
- Cloak of Shadows no longer darkens the screen. <!-- skills.txt Cloak of Shadows cltstfunc empty; deviations 04 -->
- Most summons, traps and walls start acting up to 0.8 seconds later than in PD2. <!-- summon_think.cpp: first think at +25 frames, PD2 +6 -->
- Ctrl + click on a skill spends 5 points. You can change the number in skillpoints.txt. <!-- core-ui/skillpoints.txt SkillPointsPerCtrlClick; bulk_skill_points.h -->

### Game changes
- More regular and elite packs in selected areas. Campaign and map monsters move faster and notice you from further away. <!-- balanced-density, campaign-difficulty -->
- Random unique monsters pick some modifiers at new odds. In Nightmare and Hell, Mana Burn, Teleportation and Spectral Hit are rarer and Multiple Shots is more common. Aura Enchanted is more common in Hell. <!-- monumod.txt upick (N)/(H): 4/3, 4/3, 4/3, 10/15, aura (H) 10; baseline 6 -->
- Chests in terrorized Hell zones can drop every rune, up to Zod. <!-- terror_zone_chests.cpp -->
- Tyrael hires Ascendants as soon as you reach the Pandemonium Fortress. <!-- merc_rules.cpp: hire level 1 -->
- Unique maps are no longer Chronicle items. A unique map you already own keeps its Chronicle line. <!-- unique-maps-chronicle (#1740) -->
- Characters at levels 20 to 24 get PD2's experience for killing higher-level monsters. <!-- level_xp.cpp -->
- Arrows, bolts and throwing weapons never run out, and weapons and armor wear at half rate, as in PD2. <!-- ammo_wear.cpp -->
- Carried gold caps at 5,000,000, as in PD2. <!-- gold_cap.cpp -->
- No crafted circlets, and more of PD2's Cube refusals. <!-- cube_refusals.h -->
- Demonic Cube rerolls keep defense, durability and requirements, as in PD2. <!-- demonic-cube-reroll -->
- The Skeleton Key opens locked chests and doors without using up a key. <!-- skeleton_key.cpp -->
- The Hellforge breaks in one click once Hephasto is dead. <!-- hellforge-shortcut -->
- Alkor takes the Jade Figurine directly and gives the Potion of Life at once. Anya thaws on touch. Meshif sails right after Duriel. <!-- Quest shortcuts -->

### Look and sound
- New Dark Cathedral interface art. <!-- register dark-cathedral-ui (files/data/hd/global/ui) -->
- Character creation has a new Moonlit Cathedral scene in HD. <!-- register moonlit-cathedral (charactercreatepanelhd.json, pd2rx/companions/cathedral-flight.dll) -->
- Amazon, Assassin, Druid, Paladin and Necromancer have new faces and better helmet fit. <!-- register mr-character-assets (head models of amazon, assassin, druid, paladin); necromancer-head-run, commit 3c2270826 -->
- 53 uniques have new HD inventory icons. <!-- register unique-hd-icons; merge/art/unique-icons (54 files) -->
- Each zone has its own darkness, storm and sound level, in place of day and night. Storms do not hurt by default. <!-- horror-night -->
- New monster, weapon, skill and voice sounds, ambiences and Act 5 town music. <!-- enhanced-sounds -->
- Bloodier deaths, brighter icons for health and mana potions, longer arrows and ragdoll physics (offline). <!-- Gore group; register bundle-d2r-ragdoll, pd2rx/companions/d2r-ragdoll -->

### Controller
- The Controller QOL Updates companion is not part of pd2rX. <!-- register drop-controller-qol (companions/manifest.json) -->
- LB + A splits a stack. LB + LT / RT turns Shared stash pages. LB + RB + A sends a stash stack to the Cube. <!-- Stacks, shared stash -->

### Requirements
- pd2rX needs D2RLoader 1.4.2-beta. <!-- install.md -->

### Bug fixes
- Fixed a crash or stop from very low Faster Hit Recovery or Faster Cast Rate. <!-- 4fe595d87 hit_recovery_floor.cpp; 4fbd2be66 cast_rate_floor.cpp -->
- Fixed crashes in the stash: item search, and clicking a stored Vial of Lightsong or Lilith's Mirror. <!-- 57c7cc3ed stash-page-grid.dll; 62bcdeec9 map_dispatch.inc, map_slots.h -->
- Fixed crashes or stops from these skills: Rabies, Raise Skeleton Archer, Mind Blast and Teleport. <!-- 7b382ec51 missiles.rabiesplague.Size 20 -> 3; 3c045b915 monstats2.necroarcher Utrans blank; 4ce27d6b9 states.progressive_mindblast setfunc/remfunc 1 -> blank; a4d64ea53 overlay.teleport_debuff.Filename -> Teleport -->
- Fixed crashes from Fists of Fire, Claws of Thunder and Blades of Ice. <!-- changelog lines 85, 88; 669be1b23 missiles.txt; d91a56bde charge missile register; core-rules missile/client_hits.cpp -->
- Fixed crashes from throwing fire, gas and cold potions. <!-- 4c5ffcea5 core-rules/missile/potions.cpp, register throwing-potion-skill -->
- Valkyries, Decoys and Shadows with Blade Sentinel no longer stop the game. <!-- 62a70358f summon_sequence_skills.cpp; e3d6ec947 blade_sentinel.cpp -->
- Fixed crashes or errors with several map bosses and in Rathma's arena. <!-- 5c947d713 monster_summon_list.cpp; a943395f5 AshenBoss and DjinnDarkBoss bolts; dda377019 necropolis_2.ds1 -->
- Beacons of Hope drop again when the shared stash has many pages. <!-- 0a0efc1ed beacon.h, treasureclassex.txt -->
- A rolled Tier 4 map is no longer lost when dropped on a stored one. <!-- 71221ee1b map_stack.h -->
- Socketing from a held stack sends the rest back to the stash. <!-- 547238f46 stack_split.cpp, stash_stacks.cpp -->
- Your mercenary no longer dies in town from poison or other lasting damage. <!-- 5b7db09f7 core-rules/merc_rules.cpp, register prevent-merc-death-in-town -->
- Fixed PD2 rules: chance to hit, and critical and deadly strike. <!-- 2fe3d340e register combat-rules-142; 8a26bcd81 strikes.cpp, missile_strikes.cpp -->
- Crushing blow on map bosses now works as in PD2. <!-- b2b415487 core-rules, changelog line 87: divisor 30, 45 at range -->
- Baal's waves arrive 5 seconds after the taunt, as in PD2. <!-- 4ded42ba0 baal_wave_delay.cpp -->
- Item skills that trigger on casting or on block work again. <!-- 99453229b register cast-triggers -->
- Map portals and event altars work again. <!-- e9b015973 register object-functions -->
- Controller: fixed the Compendium, Materials tab and Shared stash. <!-- e6ad67931 bankexpansionlayouthd.json; 85431dd7e map_tab_view.h, map_ui.inc; b77670af9 controller_split.cpp; 06881bdde stash_tabs.cpp -->

<!-- Outdated entries left out: old hotkeys (Alt + right click to Cube; line 238), "within 4 yards" (native units), Engraved Bronze and "darker theme" lines, "MapSense marks drops with light beams" / "leaves beams to the loot filter" (only Pul to Zod beams are off), "drops come later", "1-3 Soul Points each", "Soul Shards five times as often", partial-stack pickup "for now", "Darker nights ... after dark".
Entries not listed here are left out as minor.
Dropped: "loot filter with MapSense on 1.4.2" (fix a9ce67c86 was for the earlier filter DLL, which register ruff-loot-filter replaced).
open: whether the Maps tab needs the same pd2rX build on host and guests (changelog only). -->
