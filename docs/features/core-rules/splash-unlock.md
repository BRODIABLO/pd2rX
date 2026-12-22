# Splash tier 1 unlock (pd2rX)

pd2rX rule ([BRODIABLO/Diablo#1359](https://github.com/BRODIABLO/Diablo/issues/1359)). When Corpsefire
(superunique row 40) dies, every player in the Den of Evil (level 8) whose saved `splash_tier` is 0 goes to 1, whoever
the killer was. Players at T1 or above, and players outside the Den, keep their tier. He respawns in every game and
difficulty, so a character that skipped him can return.

Code: `plugin/core-rules/splash_unlock/` (status word `splashunlock`). Log lines start with `splash-unlock:`.
Host check: `plugin/tests/splash_unlock_check.cpp`.
