// Which auras scale their damage by range (BRODIABLO/Diablo#970).
// No engine types here: monster_aura.cpp has the hooks, plugin/tests/monster_aura_check.cpp the host check.
#pragma once

#include <cstdint>

namespace pd2r::monster_aura {

// The auras whose damage D2R scales by range (0x560fe1 to 0x5610a5): Holy Fire, Holy Freeze, Holy Shock, Sanctuary,
// MonHolyFreeze, MonHolyFire, MonHolyShock. It asserts on every other skill.
constexpr auto ScalesByRange(int32_t skillId) noexcept -> bool {
	switch (skillId) {
		case 102: case 114: case 118: case 119: case 365: case 368: case 369: return true;
		default: return false;
	}
}

}  // namespace pd2r::monster_aura
