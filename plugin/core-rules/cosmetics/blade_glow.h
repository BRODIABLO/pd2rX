// When Holy Sword's blade glow belongs on a player (BRODIABLO/Diablo#1868), without engine types, so a host check covers it
// (plugin/tests/blade_glow_check.cpp). D2R puts the state's overlay on the hand bone whatever the hand holds.
#pragma once

#include "parry_roll.h"

#include <cstdint>

namespace pd2::glow {

enum class Step : uint8_t { None, Add, Remove };

// `weaponClass` is D2R's composit class of the player's active weapon set
constexpr auto Wanted(bool state, bool dead, int32_t weaponClass) noexcept -> bool {
	return state && !dead && weaponClass == parry::WeaponClass2HS;
}

// D2R itself adds the overlay with the state and removes it with it, so only a difference is changed
constexpr auto Next(bool wanted, bool drawn) noexcept -> Step {
	return wanted == drawn ? Step::None : wanted ? Step::Add : Step::Remove;
}

}  // namespace pd2::glow
