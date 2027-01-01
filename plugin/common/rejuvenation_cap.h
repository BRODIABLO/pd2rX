// core-rules: PD2's limit on a rejuvenation potion: one potion restores at most 2000 life and 2000 mana (BRODIABLO/Diablo#2185).
// ProjectDiablo.dll 0x10384100 clamps the gain to 0x7d000 after the percentage and after the cut to the maximum.
// Shared by core-rules (the game's own potions) and merc-belt (its own drink). Life and mana are in 1/256 points.
#pragma once

#include <cstdint>

namespace rejuvenation {

inline constexpr int32_t Cap = 2000 * 256;

// What to take back after the game gave the whole gain.
constexpr auto Excess(int32_t before, int32_t after) noexcept -> int32_t {
	const int64_t over = int64_t {after} - before - Cap;
	return over > 0 ? static_cast<int32_t>(over) : 0;
}

}  // namespace rejuvenation
