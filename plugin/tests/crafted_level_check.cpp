// Crafted level requirement (#1866, BRODIABLO/Diablo#1426): D2R's bonus goes, on the item and on crafted fillers.
#include "crafted_level.h"

#include <cstdio>

using pd2::craftedlevel::Crafted;
using pd2::craftedlevel::Host;
using pd2::craftedlevel::Own;
using pd2::craftedlevel::PercentEntry;
using pd2::craftedlevel::PercentFor;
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
static_assert(Host(69, 69, 50, 3, 0).pd2 == 50);
static_assert(Host(69, 69, 50, 55, 0).pd2 == 55);  // the helm's own part is between the two
static_assert(Host(75, 69, 50, 75, 0).pd2 == 75);  // the helm's own part wins in both
static_assert(Host(72, 69, 50, 3, 3).pd2 == 53);
static_assert(Host(40, 6, 6, 40, 0).pd2 == 40);
// a magic or rare host keeps its automagic requirement under a crafted filler (a Chromatic paladin shield: 42)
static_assert(Host(50, 50, 20, Own({.affix = 10, .automagic = 42}, 0), 0).pd2 == 42);
// and a crafted item still ignores its automagic, as D2R does
static_assert(Crafted({.affix = 5, .affixes = 1, .automagic = 42}, 99, false) == 5);

// a mastery's requirement percent (Levitate, -30% on weapons) applies to both levels: a crafted weapon needs 35
static_assert(WithPercent(69, -30) == 49);
static_assert(WithPercent(50, -30) == 35);
static_assert(Host(49, 69, 50, 3, 0, 0, -30).d2r == 49);
static_assert(Host(49, 69, 50, 3, 0, 0, -30).pd2 == 35);
// no percent explains D2R's level: the model's value differs from it, so D2R's level is kept
static_assert(Host(49, 69, 50, 3, 0).d2r == 69);
static_assert(Host(49, 69, 50, 3, 0).d2r != 49);

// only entries on a layer the item belongs to count; layer 0 is no item type
constexpr int32_t Weapon = 45;
constexpr auto IsWeapon = [](int32_t type) { return type == Weapon; };
constexpr PercentEntry Entries[] = {{.layer = Weapon, .value = -30}, {.layer = 50, .value = -10}, {.layer = 0, .value = -5}};
static_assert(PercentFor(Entries, 3, IsWeapon) == -30);
static_assert(PercentFor(Entries + 1, 2, IsWeapon) == 0);
static_assert(PercentFor(Entries + 2, 1, [](int32_t) { return true; }) == 0);

int main() {
	std::puts("crafted_level_check: ok (compile-time)");
	return 0;
}
