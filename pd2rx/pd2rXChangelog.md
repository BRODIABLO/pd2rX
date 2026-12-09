# pd2rX changelog

Player-facing changes, newest first. Entries follow PD2R unless noted. A bot folds each pull request's
`pd2rx/changelog.d/` fragment into `## Unreleased` on merge; never edit this file by hand
(see `pd2rx/README.md`).

## Unreleased

#### Bug Fixes

- The Ashen Plains boss and the dark Djinn boss no longer crash the game when they cast their bolt (#2)
- Crushing blow takes a thirtieth of a map boss's life (a forty-fifth at range), as in PD2 (#238)
- Fists of Fire and Blades of Ice charge effects, and Claws of Thunder's charge-3 bolts, no longer crash the game.
- Hovering Shadow Master or Shadow Warrior in the skill tree or skill picker no longer crashes the game: their tooltip line for the bonus per level has its text again.

#### Skills

- Blaze gives Phasing while active, as in PD2 Season 14: walk through monsters.

#### Changes

- Characters at levels 20 to 24 get PD2's experience for killing higher-level monsters: full experience up to 2 levels above, three quarters from 3 levels above, and about 5% from 9 levels above (10 at levels 23 and 24).
