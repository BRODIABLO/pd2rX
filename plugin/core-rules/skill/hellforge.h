// Hellforge breaks on click (BRODIABLO/Diablo#1380): once Hephasto is dead, one click breaks the forge, with no soulstone and
// no hammer. The decision rules are here so a host check can run them without the game.
#pragma once

#include <cstdint>

namespace pd2::hellforge {

inline constexpr int32_t OperateFn = 49;       // objects.txt: the Hellforge's operate function
inline constexpr int32_t Quest = 0x18;         // the Hell's Forge quest object the operate asks for
inline constexpr uint32_t QuestRecord = 0x1b;  // its place in a player's quest record
inline constexpr uint32_t FlagGranted = 0;     // Cain has thanked the player
inline constexpr uint32_t FlagPending = 1;     // the forge is broken, Cain's thanks wait
inline constexpr uint8_t DifficultyCount = 3;
inline constexpr uint32_t Hephasto = 409;      // monstats row

// The forge's object modes
inline constexpr int32_t ModeEmpty = 0;   // no soulstone on it
inline constexpr int32_t ModeStone = 2;   // the soulstone lies on it, the hammer strikes it from here
inline constexpr int32_t ModeBroken = 3;  // smashed, the reward drops

inline constexpr int32_t StrikesBeforeLast = 2;  // the native operate breaks the forge on the third strike

// The key of a hosted game is never 0, so 0 stands for "no game".
inline constexpr auto HephastoDead(uint64_t gameKey, uint64_t deathKey) noexcept -> bool {
	return gameKey != 0 && gameKey == deathKey;
}

// While the soulstone is being laid (mode 1) the click is stock's; the next one breaks the forge.
inline constexpr auto BreaksOnClick(bool questOpen, bool granted, bool pending, bool hephastoDead, int32_t mode) noexcept -> bool {
	return questOpen && !granted && !pending && hephastoDead && (mode == ModeEmpty || mode == ModeStone);
}

}  // namespace pd2::hellforge
