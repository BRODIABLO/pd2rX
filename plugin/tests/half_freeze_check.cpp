// Half freeze duration (#1864, BRODIABLO/Diablo#1426): only a hit's chill and freeze are rejected, only from 2 points up.
#include "half_freeze.h"

#include <cstdio>

using D2RL::Combat::Origin;
using pd2::halffreeze::Rejects;

static_assert(Rejects(Origin::Freeze, 2));
static_assert(Rejects(Origin::Chill, 2));
static_assert(Rejects(Origin::Chill, 3));
static_assert(!Rejects(Origin::Freeze, 1));  // D2R halves one point itself
static_assert(!Rejects(Origin::Chill, 0));
static_assert(!Rejects(Origin::Native, 2));  // a chill from a skill or a curse, not from a hit
static_assert(!Rejects(Origin::Poison, 2));

int main() {
	std::puts("half_freeze_check: ok (compile-time)");
	return 0;
}
