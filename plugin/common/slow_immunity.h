// core-rules: which slows and curses a prime evil or a map boss ignores (#2004, #2219, BRODIABLO/Diablo#2186), without engine types, so a host check covers it
// (plugin/tests/slow_prime_evil_check.cpp). The listener is plugin/core-rules/skill/slow_prime_evil.cpp.
#pragma once

#include "boss_sets.h"

#include <D2RLPlugin/combat.h>

#include <cstdint>
#include <optional>

namespace pd2::slow {

inline constexpr uint32_t LifeTapState = 58;       // states.txt lifetap
inline constexpr uint32_t DecrepifyState = 60;     // states.txt decrepify
inline constexpr uint32_t SlowMissilesState = 87;  // states.txt slowmissiles

enum class Rule : uint32_t { None, ItemSlow, SlowMissiles, Decrepify, LifeTap };

// The PD2 rule a timed state falls under, before the target's monstats row is read. Item slow goes by its origin: the
// same state from a skill still slows a prime evil. Decrepify and Life Tap go by their state, whoever casts them; the other
// curses have no rule. Inner Sight (state 17) runs Slow Missiles' skill function but is another state. A player is never immune (PD2's player-vs-player refusal is not ported: PvP is cut).
constexpr auto RuleFor(D2RL::Combat::Origin origin, uint32_t state, D2RL::Lifecycle::UnitType target) noexcept -> Rule {
	if (target != D2RL::Lifecycle::UnitType::Monster) {
		return Rule::None;
	}
	if (origin == D2RL::Combat::Origin::ItemSlow) {
		return Rule::ItemSlow;
	}
	return state == SlowMissilesState ? Rule::SlowMissiles
	       : state == DecrepifyState  ? Rule::Decrepify
	       : state == LifeTapState    ? Rule::LifeTap
	                                  : Rule::None;
}

// Life Tap's rule goes by class, not by `primeevil`: PD2's state helper 0x1036d840 tests the sets 0x105de9d8 and 0x105de9b0
// (filled by 0x101910b0 and 0x10191110), the dungeon bosses and mid bosses. Every other prime evil takes Life Tap.
constexpr auto LifeTapImmune(uint32_t classId) noexcept -> bool {
	const auto id = static_cast<int32_t>(classId);
	return native_area::IsDungeonBoss(id) || native_area::In(native_area::DungeonMidBosses, id);
}

// The unit's monstats `primeevil` cell, for a monster; empty when a service does not answer (slow_prime_evil.cpp, whose rule
// installs first).
auto PrimeEvil(const D2RL::PluginContext* context, const D2RL::Lifecycle::UnitIdentity& monster) noexcept -> std::optional<bool>;

}  // namespace pd2::slow
