// Anya thaws on touch (BRODIABLO/Diablo#1378): the frozen Anya needs no potion from Malah. The decision rule is here so a
// host check can run it without the game.
#pragma once

#include <cstdint>

namespace pd2::anyathaw {

inline constexpr int32_t PrisonOfIce = 0x21;  // the quest the frozen Anya's operate asks for
inline constexpr uint32_t FlagGranted = 0;    // both rewards were collected
inline constexpr uint32_t FlagPending = 1;    // Anya is free, a reward is waiting in town
inline constexpr uint8_t DifficultyCount = 3;

enum class Touch {
	Stock,   // the native answer stands
	Thaw,    // no potion: thaw her as if the player had one
	Nothing  // this player already freed her: no "tell Malah" line, which would send them for a potion
};

// `known` is false when the quest or the player's quest record could not be read.
inline constexpr auto OnTouch(bool hasPotion, bool known, bool granted, bool pending) noexcept -> Touch {
	if (hasPotion || !known) {
		return Touch::Stock;
	}
	return granted || pending ? Touch::Nothing : Touch::Thaw;
}

}  // namespace pd2::anyathaw
