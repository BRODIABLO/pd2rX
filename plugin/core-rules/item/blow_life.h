// The life a normal hit's crushing blow takes through the loader's event, and what the damage meter gets for it
// (BRODIABLO/Diablo#1555). No engine or SDK headers, so plugin/tests/blow_life_check.cpp exercises it.
#pragma once

#include <algorithm>
#include <cstdint>

namespace itemrules {

// PD2 writes trunc(life - blow), at least 0, so a fraction of 1/256 life counts for the blow. The loader writes
// life - damage: this is the damage that leaves the same life.
constexpr auto BlowLifeTaken(int32_t life, double blow) noexcept -> int32_t {
	return life - std::max(static_cast<int32_t>(life - blow), 0);
}

// A hit's blow while the loader runs it: the damage asked for, and PD2's amount before it was rounded to that.
struct HitBlow {
	bool active;
	int32_t damage;
	double blow;
};

// The amount to credit for `damage`: PD2's own for a hit's blow, `damage` when another plugin changed it or for Smite.
constexpr auto BlowToCredit(const HitBlow& hit, int32_t damage) noexcept -> double {
	return hit.active && hit.damage == damage ? hit.blow : damage;
}

}  // namespace itemrules
