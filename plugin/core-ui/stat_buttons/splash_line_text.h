// core-ui: the text of the splash ladder's panel line (BRODIABLO/Diablo#1361). No engine types, so a host check covers
// it (plugin/tests/splash_panel_check.cpp).
#pragma once

#include "splash_ladder.h"

#include <cstddef>
#include <cstdint>

namespace splash_line {

// The radius melee splash searches (plugin/core-rules/skill/melee_splash.cpp): the tier's base, plus 1 per 20 of the
// splashing unit's own inc_splash_radius and 1 per 20 of the sum on its weapon's item-type layers, each rounded down.
constexpr auto TotalRadius(int32_t tier, int32_t own, int32_t weaponTypes) noexcept -> int32_t {
	namespace ladder = pd2rx::splash;
	return ladder::Radius(tier, ladder::RadiusBonus(own) + ladder::RadiusBonus(weaponTypes));
}

inline auto Text(int32_t tier, int32_t own, int32_t weaponTypes, char* out, size_t size) noexcept -> int {
	return pd2rx::splash::PanelText(tier, TotalRadius(tier, own, weaponTypes), out, size);
}

}  // namespace splash_line
