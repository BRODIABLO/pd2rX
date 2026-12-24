// Crafted level requirement (#1866, BRODIABLO/Diablo#1426): D2R's bonus goes, on the item and on crafted fillers.
#include "crafted_level.h"

#include <cstdio>

using pd2::craftedlevel::Crafted;
using pd2::craftedlevel::Host;
using pd2::craftedlevel::Own;
using pd2::craftedlevel::WithPercent;
using pd2::craftedlevel::Terms;

constexpr Terms Amulet {.affix = 53, .affixes = 4};
static_assert(Crafted(Amulet, 99, true) == 75);
static_assert(Crafted(Amulet, 99, false) == 53);
// D2R's cap holds the affix part below the maximum level
constexpr Terms Capped {.affix = 75, .affixes = 6};
static_assert(Crafted(Capped, 99, true) == 98);
static_assert(Crafted(Capped, 99, false) == 75);
// a base, a filler or a skill above the affixes wins; item_levelreq adds on top
static_assert(Crafted({.affix = 5, .affixes = 1, .base = 40}, 99, false) == 40);
static_assert(Crafted({.affix = 5, .affixes = 1, .fillers = 50, .stat = 3}, 99, false) == 53);
static_assert(Crafted({.affix = 5, .affixes = 1, .skills = 30}, 99, false) == 30);
static_assert(Crafted({.affix = 5, .affixes = 1, .stat = -20}, 99, false) == 0);

// a helm holding a crafted jewel: D2R says 69, the jewel without the bonus 50
static_assert(Host(69, 69, 50, 3, 0) == 50);
static_assert(Host(69, 69, 50, 55, 0) == 55);  // the helm's own part is between the two
static_assert(Host(75, 69, 50, 75, 0) == 75);  // the helm's own part wins in both
static_assert(Host(72, 69, 50, 3, 3) == 53);
static_assert(Host(40, 6, 6, 40, 0) == 40);
// a magic or rare host keeps its automagic requirement under a crafted filler (a Chromatic paladin shield: 42)
static_assert(Host(50, 50, 20, Own({.affix = 10, .automagic = 42}, 0), 0) == 42);
// and a crafted item still ignores its automagic, as D2R does
static_assert(Crafted({.affix = 5, .affixes = 1, .automagic = 42}, 99, false) == 5);

// a mastery's requirement percent (Levitate) applies to both levels
static_assert(WithPercent(75, -30) == 53);
static_assert(WithPercent(53, 0) == 53);
static_assert(Host(49, 69, 50, 3, 0, -30) == 35);
static_assert(Host(53, 69, 50, 3, 0, -30) == 53);  // the host's own part wins

int main() {
	std::puts("crafted_level_check: ok (compile-time)");
	return 0;
}
