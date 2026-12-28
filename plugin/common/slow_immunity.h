// core-rules: which slows a prime evil ignores (#2004, #2219), without engine types, so a host check covers it
// (plugin/tests/slow_prime_evil_check.cpp). The listener is plugin/core-rules/skill/slow_prime_evil.cpp.
#pragma once

#include <D2RLPlugin/combat.h>

#include <cstdint>
#include <optional>

namespace pd2::slow {

inline constexpr uint32_t SlowMissilesState = 87;  // states.txt slowmissiles

enum class Rule : uint32_t { None, ItemSlow, SlowMissiles };

// The PD2 rule a timed state falls under, before the target's monstats row is read. Item slow goes by its origin: the
// same state from a skill or a curse still slows a prime evil. Inner Sight (state 17) runs Slow Missiles' skill function
// but is another state. A player is never immune (PD2's player-vs-player refusal is not ported: PvP is cut).
constexpr auto RuleFor(D2RL::Combat::Origin origin, uint32_t state, D2RL::Lifecycle::UnitType target) noexcept -> Rule {
	if (target != D2RL::Lifecycle::UnitType::Monster) {
		return Rule::None;
	}
	if (origin == D2RL::Combat::Origin::ItemSlow) {
		return Rule::ItemSlow;
	}
	return state == SlowMissilesState ? Rule::SlowMissiles : Rule::None;
}

// The unit's monstats `primeevil` cell, for a monster; empty when a service does not answer (slow_prime_evil.cpp, whose rule
// installs first).
auto PrimeEvil(const D2RL::PluginContext* context, const D2RL::Lifecycle::UnitIdentity& monster) noexcept -> std::optional<bool>;

}  // namespace pd2::slow
