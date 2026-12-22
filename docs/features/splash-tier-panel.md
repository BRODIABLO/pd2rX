# Splash tier line on the Advanced Stats panel

pd2rX, BRODIABLO/Diablo#1361 (parent #1357). The player's Advanced Stats panel shows one fixed line between its title
and its stat list: `Splash Tier N : X%, radius R`. It always shows, with or without a splash source equipped.

- `N` and `X` come from the character's `splash_tier` stat and the ladder in `plugin/common/splash_ladder.h`.
- `R` is the radius melee splash searches: the tier's base, plus 1 per 20 of the character's `inc_splash_radius`, plus
  1 per 20 of the sum on the equipped weapon's item-type layers (the masteries). A bonus a skill gives only while it
  runs counts only while it is on the character.
- core-ui (`plugin/core-ui/stat_buttons/splash_line.cpp`, part `splashline`) writes the line into the layouts'
  `SplashTier` text widget while the panel is visible. It reads the widget back and writes again only when the line
  changed or the panel was rebuilt, and logs each write as `splash line:`.

`splash_line::Write` takes the panel, the widget, the unit that holds the tier and the unit that splashes, so another
panel can show the same line.
