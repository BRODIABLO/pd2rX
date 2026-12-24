// Which end overlay a dying Hydra head plays, and which auras scale their damage by range (BRODIABLO/Diablo#970).
// No engine types here: monster_aura.cpp has the hooks, plugin/tests/monster_aura_check.cpp the host check.
#pragma once

#include <cstdint>

namespace pd2r::monster_aura {

// monstats.txt ids: D2R's three Hydra heads, and the three MonHydra summons (Bremm Sparkfist and other casters)
// (pd2rx/tests/test_monster_aura.py checks the names)
constexpr int32_t Hydra1 = 351;
constexpr int32_t MonHydra1 = 803;
constexpr int32_t HydraHeads = 3;

// The class D2R's `overlay = class - 173` is right for: 351 to 353 are overlays 178 to 180 (hydra_end1 to 3).
// D2R only asks for a monster whose BaseId is one of its own three heads, so any other class plays the first one's end.
constexpr auto HydraEndClass(int32_t classId) noexcept -> int32_t {
	if (classId >= Hydra1 && classId < Hydra1 + HydraHeads) {
		return classId;
	}
	if (classId >= MonHydra1 && classId < MonHydra1 + HydraHeads) {
		return Hydra1 + (classId - MonHydra1);
	}
	return Hydra1;
}

// The auras whose damage D2R scales by range (0x560fe1 to 0x5610a5): Holy Fire, Holy Freeze, Holy Shock, Sanctuary,
// MonHolyFreeze, MonHolyFire, MonHolyShock. It asserts on every other skill.
constexpr auto ScalesByRange(int32_t skillId) noexcept -> bool {
	switch (skillId) {
		case 102: case 114: case 118: case 119: case 365: case 368: case 369: return true;
		default: return false;
	}
}

}  // namespace pd2r::monster_aura
