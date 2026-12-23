// The attack rating a Blade Sentinel takes from its owner (BRODIABLO/Diablo#1460).
// No engine types here: blade_sentinel.cpp has the hook, plugin/tests/blade_sentinel_check.cpp the host check.
#pragma once

#include <cstdint>

namespace pd2r::blade_sentinel {

constexpr int32_t StatToHit = 19, StatDexterity = 2;  // the same rows in PD2's and our itemstatcost

// `stock` is D2R's attack rating, which accepts only a player: never called for a monster owner (a Shadow, or the
// sentinel itself when its owner is gone). PD2 gives a monster's sentinel its tohit + 5 x dexterity.
template <typename Stock, typename Stat>
constexpr auto OwnerRating(bool monster, Stock stock, Stat stat) noexcept -> int32_t {
	return monster ? stat(StatToHit) + 5 * stat(StatDexterity) : stock();
}

}  // namespace pd2r::blade_sentinel
