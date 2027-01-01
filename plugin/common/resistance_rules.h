// core-rules: PD2's last resistance step (BRODIABLO/Diablo#2178), without engine types, so a host check covers it
// (plugin/tests/resistance_rules_check.cpp). The listeners are in plugin/core-rules/skill/resistance_rules.cpp.
//
// PD2 (ProjectDiablo.dll 0x10302f30, its pierce step 0x10302260), for each damage type and for the cold, freeze and poison
// lengths: resist - pierce; below 0 and the attacker's root owner a player, half of it, toward 0; then the floor of -100.
// A player's or mercenary's maximum is min(75 + stat, 90); a player's summon stops at 90. The poison length has no maximum
// stat: a player's or mercenary's stops at 75 in both games.
// D2RCore 1.4.2 (0x476860, 0x477211): no half, min(75 + stat, 95), no maximum for a summon. Physical stops at 50 in both.
#pragma once

#include <algorithm>
#include <cstdint>

namespace pd2::resist {

inline constexpr int32_t BaseMaximum = 75;     // what the game adds to a maximum resistance stat
inline constexpr int32_t HighestMaximum = 90;
inline constexpr int32_t Floor = -100;

// A player's or mercenary's total of a maximum resistance stat. A lower total, or a negative one, stays.
constexpr auto MaximumStat(int32_t total) noexcept -> int32_t { return std::min(total, HighestMaximum - BaseMaximum); }

// The resistance before the game's floor. The game's own value is it, except at the floor.
constexpr auto BeforeFloor(int32_t resistance, int32_t beforeFloor) noexcept -> int32_t {
	return resistance == Floor ? std::min(beforeFloor, Floor) : resistance;
}

// A trap's hit without its caster's pierce, before the floor: MitigationEvent has no field for it that a listener can
// change. sentry_pierce.cpp is first in the chain and sets it anew at every event; resistance_rules.cpp reads it in the
// same event, on the same thread.
struct Unpierced {
	bool set = false;
	int32_t beforeFloor = 0;
};
inline thread_local Unpierced t_unpierced {};

// What a monster hit by `playerAttacker` has in PD2. `resistance` is after pierce and before the floor.
constexpr auto Monster(int32_t resistance, bool playerAttacker, bool playerSummon) noexcept -> int32_t {
	if (resistance < 0) {
		return std::max(playerAttacker ? resistance / 2 : resistance, Floor);  // C++ divides toward 0, as PD2 does
	}
	return playerSummon ? std::min(resistance, HighestMaximum) : resistance;
}

// A length in frames that the game worked out with resistance `from`, for resistance `to`. Below 0 it gives back exactly
// the length before resistance; the game drops the fraction. Nothing is left to work with at 100.
constexpr auto Length(int32_t frames, int32_t from, int32_t to) noexcept -> int32_t {
	if (frames <= 0 || from == to || from >= 100) {
		return frames;
	}
	const int64_t left = 100 - static_cast<int64_t>(from);
	const int64_t full = (static_cast<int64_t>(frames) * 100 + left - 1) / left;
	return static_cast<int32_t>(std::min<int64_t>(full * (100 - static_cast<int64_t>(to)) / 100, INT32_MAX));
}

}  // namespace pd2::resist
