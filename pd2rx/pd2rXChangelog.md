# pd2rX changelog

Player-facing changes, newest first. Entries follow PD2R unless noted. A bot folds each pull request's
`pd2rx/changelog.d/` fragment into `## Unreleased` on merge; never edit this file by hand
(see `pd2rx/README.md`).

## Unreleased

#### Bug Fixes

- Revive Overhaul and Rack Randomizer now both install together at startup.
- Mercenaries no longer die in town from poison or other lingering damage.
- Fists of Fire's meteor no longer crashes the game when it lands.
- The Ashen Plains boss and the dark Djinn boss no longer crash the game when they cast their bolt (#2)
- Crushing blow takes a thirtieth of a map boss's life (a forty-fifth at range), as in PD2 (#238)
- Fists of Fire and Blades of Ice charge effects, and Claws of Thunder's charge-3 bolts, no longer crash the game.
- Hovering Shadow Master or Shadow Warrior in the skill tree or skill picker no longer crashes the game: their tooltip line for the bonus per level has its text again.

#### Skills

- Hovering Raise Skeleton or Dopplezon no longer crashes the game.
- Revive now raises Champions and Uniques with their modifiers and auras, and revives follow you closely.
- Shadow Master stays in melee and keeps its target instead of fleeing or picking a new one.
- Blaze gives Phasing while active, as in PD2 Season 14: walk through monsters.

#### Changes

- Characters at levels 20 to 24 get PD2's experience for killing higher-level monsters: full experience up to 2 levels above, three quarters from 3 levels above, and about 5% from 9 levels above (10 at levels 23 and 24).

#### Interface

- New hotkeys: Ctrl + right click identifies, Ctrl + Shift + right click drops, Alt + right click sends to the Cube, Shift + right click no longer stashes; the Cube fills from the bottom-right and Ctrl + click moves an equipped item into an open Cube.

#### Fixes

- Fixed a crash when casting Mind Blast.

#### Items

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
