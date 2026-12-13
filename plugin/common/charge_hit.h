// core-rules: PD2 srvdo 170's charge-up hit rules without engine types, so a host check covers them (plugin/tests/charge_hit_check.cpp).
// Read from ProjectDiablo.dll 0x103b2cd0 (docs/research/skills/w29-assassin-finishers.md): the roll's result decides
// whether charges are added, the applied hit's result whether they stay.
#pragma once

#include <cstdint>

namespace pd2::charge_hit {

inline constexpr uint16_t ResultHit = 0x1;
// PD2 tests these on both results (0x103b2e5b, 0x103b2fca): a result with any of them builds no charge and, after the
// fill, takes the added ones back. PD2 skips the test only for a player target in its PvP levels 157, 159 and 166
// (0x1037c890), which the port cuts (docs/deviations/01-features-cut.md), so here it holds for every target.
inline constexpr uint16_t ResultNotCounted = 0x8390;

constexpr auto Counts(uint16_t result) noexcept -> bool {
	return (result & ResultHit) != 0 && (result & ResultNotCounted) == 0;
}

// Charges a counted hit adds: this skill's count goes to the shared count + 1, at most 3 (PD2 adds one at a time while
// the count is at most the shared one; its adder caps at 3).
constexpr auto ChargesToAdd(int32_t current, int32_t shared) noexcept -> int32_t {
	const int32_t target = (shared + 1 < 3 ? shared + 1 : 3);
	return current < target ? target - current : 0;
}

// Vanilla 0x91e30 (D2R 0x56cbe0, the progressive effects) runs only on the hit that made the first charge, and not for
// the progressive_steal skills (aurastat1 319: Cobra Strike, RakanothStrike), whose steal list PD2 adds itself.
inline constexpr int32_t StatProgressiveSteal = 319;
constexpr auto RunsProgressiveEffects(int32_t added, int32_t charges, int32_t aurastat1) noexcept -> bool {
	return added > 0 && charges == 1 && aurastat1 != StatProgressiveSteal;
}

// The count a miss leaves: the added charges are taken back; 0 drops the list. The timer AddCharge reset stays reset.
constexpr auto TakeBack(int32_t now, int32_t added) noexcept -> int32_t {
	return now > added ? now - added : 0;
}

}  // namespace pd2::charge_hit
