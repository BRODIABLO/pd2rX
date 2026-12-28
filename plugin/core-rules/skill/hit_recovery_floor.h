// The slowest hit recovery (BRODIABLO/Diablo#1965). No engine types here: hit_recovery_floor.cpp registers the rule,
// plugin/tests/hit_recovery_floor_check.cpp is the host check.
#pragma once

#include <cstdint>

namespace pd2r::hit_recovery {

constexpr uint32_t FasterHitRecovery = 99;  // itemstatcost.txt item_fastergethitrate

// The lowest faster hit recovery total a unit can have: any lower total counts as this one. D2R only needs -35, where one
// hit stops a Barbarian for a computed 26 s; -25 makes it 1 s (Vincent, 2026-12-28).
constexpr int32_t SlowestTotal = -25;

constexpr auto Floor(int32_t total) noexcept -> int32_t { return total < SlowestTotal ? SlowestTotal : total; }

// D2R's hit recovery rate in percent of the animation's own speed (0x3516c0 kind 1, then 0x350dd3). Below 0, or with the
// division by zero at -120, the game stops.
constexpr auto RatePercent(int32_t total) noexcept -> int32_t { return 50 + 120 * total / (120 + total); }
static_assert(RatePercent(SlowestTotal) > 0);

}  // namespace pd2r::hit_recovery
