// core-rules: PD2's half freeze duration rule (#1864), without engine types, so plugin/tests/half_freeze_check.cpp covers it.
#pragma once

#include <D2RLPlugin/combat.h>

#include <cstdint>

namespace pd2::halffreeze {

inline constexpr uint32_t StatHalfFreeze = 118;  // item_halffreezeduration

// PD2's freeze length check (ProjectDiablo.dll 0x10304db0): 2 or more points set a hit's freeze and cold lengths to 0.
// 1 point halves them, which D2R does itself, and 0 leaves them.
constexpr auto Rejects(D2RL::Combat::Origin origin, int32_t points) noexcept -> bool {
	return (origin == D2RL::Combat::Origin::Chill || origin == D2RL::Combat::Origin::Freeze) && points >= 2;
}

}  // namespace pd2::halffreeze
