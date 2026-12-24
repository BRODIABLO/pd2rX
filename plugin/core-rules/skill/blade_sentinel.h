// The attack rating a Blade Sentinel takes from its owner (BRODIABLO/Diablo#1460).
// No engine types here: blade_sentinel.cpp has the hook, plugin/tests/blade_sentinel_check.cpp the host check.
#pragma once

#include <cstdint>

namespace pd2r::blade_sentinel {

constexpr int32_t StatToHit = 19, StatDexterity = 2;  // the same rows in PD2's and our itemstatcost

// The rating D2R's think adds to the sentinel. `stock` is D2R's attack rating (0x3483c0), which accepts only a player: never
// called for a monster owner (a Shadow, or the sentinel itself when its owner is gone), who gets the number it computes for
// one, tohit + 5 x (dexterity - 7) with no class bonus. SentinelThink then sets PD2's rating for a monster owner.
template <typename Stock, typename Stat>
constexpr auto OwnerRating(bool monster, Stock stock, Stat stat) noexcept -> int32_t {
	return monster ? stat(StatToHit) + 5 * (stat(StatDexterity) - 7) : stock();
}

}  // namespace pd2r::blade_sentinel
