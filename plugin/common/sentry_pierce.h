// core-rules: the resistance a hit uses once the attacker's pierce is left out (#3364), without engine types, so a host
// check covers it (plugin/tests/sentry_pierce_check.cpp). The listener is plugin/core-rules/skill/sentry_pierce.cpp.
//
// D2RCore 1.4.2 (0x476860) works out one resistance R after immunity break (Sunder), then:
//   E = R - pierce, where pierce is 0 on an immune monster (R of 100 or more)
//   resistance = E > 0 ? min(E, maximum) : max(E, -100)
// MitigationEvent::beforeFloor is E and ResistanceInfo::pierce the pierce, so E + pierce is what a unit without the
// pierce stat gives. Mastery is in the damage already; flat reduction and absorb are other fields of the event.
#pragma once

#include <algorithm>
#include <cstdint>

namespace pd2::sentry {

inline constexpr int32_t MinimumResistance = -100;

constexpr auto Clamp(int32_t resistance, int32_t maximum) noexcept -> int32_t {
	return resistance > 0 ? std::min(resistance, maximum) : std::max(resistance, MinimumResistance);
}

// What the event says of the hit, and what the loader answers for the same attacker and target
struct Hit {
	int32_t resistance, beforeFloor;
	int32_t infoResistance, maximum, pierce;
};

// The answer belongs to this hit only when both give the same resistance. The loader does not cap a monster's
// (0x476c66), so a resistance above the maximum is capped here as the hit's is.
constexpr auto SameResistance(const Hit& hit) noexcept -> bool {
	return Clamp(hit.infoResistance, hit.maximum) == hit.resistance && Clamp(hit.beforeFloor, hit.maximum) == hit.resistance;
}

constexpr auto WithoutPierce(const Hit& hit) noexcept -> int32_t {
	return hit.pierce > 0 ? Clamp(hit.beforeFloor + hit.pierce, hit.maximum) : hit.resistance;
}

}  // namespace pd2::sentry
