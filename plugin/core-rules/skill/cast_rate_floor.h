// The slowest cast (BRODIABLO/Diablo#1970). No engine types here: cast_rate_floor.cpp registers the rule,
// plugin/tests/cast_rate_floor_check.cpp is the host check.
#pragma once

#include <cstdint>

namespace pd2r::cast_rate {

constexpr uint32_t FasterCastRate = 105;  // itemstatcost.txt item_fastercastrate

// The lowest faster cast rate total a unit can have: any lower total counts as this one. D2R only needs -54, where one
// Fire Bolt takes 28.6 s; -35 makes it a computed 1.08 s (Vincent, 2026-12-29, for players and monsters).
constexpr int32_t SlowestTotal = -35;

constexpr auto Floor(int32_t total) noexcept -> int32_t { return total < SlowestTotal ? SlowestTotal : total; }

// D2R's cast rate in percent of the animation's own speed (0x3516c0 kind 2, then 0x350c26). Below 0, or with the
// division by zero at -120, the game stops.
constexpr auto RatePercent(int32_t total) noexcept -> int32_t { return 100 + 120 * total / (120 + total); }
static_assert(RatePercent(SlowestTotal) > 0);

}  // namespace pd2r::cast_rate
