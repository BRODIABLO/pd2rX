# Appearance and Sound

## Weather

- Each zone has its own fixed darkness, storm and sound level. They build toward the end of each act. There is no day and night cycle. <!-- FACTS 3 "Weather": changelog 181; plugin/horror-night/horror-night.toml -->
- Ctrl+H turns it on or off. You can change the key in Options > Controls. <!-- same -->
- Storms do not hurt by default. If you turn direct hits on, a strike takes part of your maximum life but never kills. <!-- horror-night.toml [storm] direct_hits=false; FACTS 3 -->

## Sounds

There are new monster, weapon, skill, voice and ambience sounds, and new town music in Act 5. They come from Enhanced Effects, The Sounds of Variation and D2Pack. The game's volume sliders apply. The new ambiences and Act 5 music play with HD audio only. <!-- FACTS 3 "Sounds": registers enhanced-sounds-*; NOTICE.md -->

## Gore and physics

- Monster deaths are bloodier, with louder death sounds (Diablood). Corrupt Rogues keep the original death. <!-- register diablood; FACTS 3 -->
- Ragdoll physics and Ragdoll Launch come with pd2rX. They work offline only. <!-- README.md line 83; register ragdoll-launch -->
- Apocalypse, Fissure and Leap Attack throw their kills nearly straight up. Meteor, Volcano and Corpse Explosion throw them up and out. <!-- register ragdoll-launch -->
- Ragdoll settings are in d2rloader\config\d2r-ragdoll.toml, inside the pd2rX mod folder. <!-- FACTS 5a -->

## Things that are easier to see

- Health and mana potions have brighter icons. This covers eight of the ten: all but the middle tier. Rejuvenation potions are unchanged. <!-- register better-potion-visibility header -->
- Item tooltips have a solid black background. In HD graphics, ground item labels are darker too. <!-- register caleb-hud: _profilehd.json why, _profilelv.json why (legacy labels unchanged) -->
- Item names start with a small icon. Potions also show their tier, and Superior items show "sup". <!-- pd2rXChangelog "Item names show Caleb icons"; caleb-pictograms.toml header -->
- Maps, runes, uber materials, orbs, grimoires and shards have their own icons. Arrows and bolts show their tier beside a quiver or a bolt case. <!-- item-glyph-gaps.toml header; arrow-bolt-glyphs.toml header -->
- Throwing potions show a flask in flight, so they do not look like potions you drink. <!-- register throwing-potion-glyph why -->
- Arrows are longer and thicker in HD, for players and monsters. <!-- register bkvince-hd-arrow -->
- Objects you can loot show a blue flame. <!-- register caleb-hud; changelog 232 -->
- Holy Sword makes the sword blade glow (HD only). <!-- register 1868-holy-sword-glow -->
- Lesser Hydra is smaller than Hydra. <!-- register lesser-hydra-smaller -->
- Cold throwing potions are blue and lightning ones are yellow. <!-- files/data/hd/items/weapon/pd2/invcpl.json, invlpl.json -->

## Interface and characters

- The interface uses Dark Cathedral art: iron frames, crimson-lit buttons and a Cathedral Devil. <!-- changelog "The UI takes the Dark Cathedral art"; FACTS 5a: changelog statements are used; register dark-cathedral-ui -->
- Character creation and selection take place in a moonlit cathedral, in every act. <!-- changelog 231 and Moonlit Cathedral lines; register moonlit-cathedral; FACTS 5a -->
- The character screen shows a gothic chapel and graveyard under a full moon, with a dark red-framed character list and menu. <!-- LIVE-1 A1 -->
- The inventory and stash panels have dark red frames. <!-- LIVE-1 A1 inventory and stash -->
- The Amazon no longer looks around while she stands, in the field or in town. The Necromancer, Paladin, Druid and Assassin no longer look around in town or on the character select screen. <!-- register quiet-fidgets: amazon why; "the next four entries also quiet the town look-around" (#1287) -->
- Some characters have new faces, updated animations and better helmet fit. <!-- changelog "Four classes get new faces, three get updated animations"; register mr-character-assets -->
- The stat buttons hide when you have no stat points to spend. <!-- register stat-button-hide (#1356) -->

## Alternate skins

29 Unique items and Natalya's Shadow can rarely drop with another look. <!-- register alt-skins-rule why; FACTS 3 -->

<!-- open / left out:
- front-end art names (Moonrise, stone/gold UI) and unique HD icons on these screens: need a side-by-side with the stock game; vendor screen not checked
- phantoms (off by default) and haunting (never starts with phantoms off): nothing to show a player
- whispers: no verdict
- "skill effects" (changelog: Volcano, Blizzard, Whirlwind): no verdict
-->
