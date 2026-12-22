// PD2's potion use in state 54 (`uninterruptable`, #3380): the decisions potion_state54.cpp makes, kept here for
// tests/potion_state54_check.cpp.
#pragma once

#include <D2RLPlugin/item_interactions.h>

#include <cstdint>

namespace pd2r::potion54 {

constexpr int32_t StateUninterruptable = 54;
constexpr int32_t StatHitpoints = 6;

// Which blocked uses pass state 54: a potion from the belt or the backpack. PD2 skips the check for every item its use
// commands name; every other item, and a potion held on the cursor, keeps D2R's block here.
constexpr auto UsePasses(D2RL::ItemInteractions::ItemUseSource source, bool potion) noexcept -> bool {
	using Source = D2RL::ItemInteractions::ItemUseSource;
	return potion && (source == Source::Belt || source == Source::Inventory);
}

// ProjectDiablo.dll 0x102f3ec0, PD2's test for the red "blocked" tint: red while the item is pending (stat list flag 2),
// or while the player is uninterruptable with no life (stat 6 below 1).
constexpr auto TintBlocked(bool pending, bool uninterruptable, int32_t life) noexcept -> bool {
	return pending || (uninterruptable && life < 1);
}

}  // namespace pd2r::potion54
