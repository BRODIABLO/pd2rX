// Meshif sails without Jerhyn (BRODIABLO/Diablo#1379): once Duriel is dead and Tyrael has sent the player home, Meshif offers
// the trip east himself. The decision rule is here so a host check can run it without the game.
#pragma once

#include <cstdint>

namespace pd2::meshifsail {

inline constexpr uint16_t MeshifClass = 0xd2;      // monster class of Meshif in Lut Gholein
inline constexpr uint16_t JerhynClass = 0xc9;      // monster class of Jerhyn
inline constexpr uint16_t JerhynLine = 0x1ba;      // string 442, A2Q6SuccessfulJerhyn: the line that sends the player to Meshif
inline constexpr uint32_t QuestIndex = 0xe;        // The Seven Tombs in a player's quest record
inline constexpr uint32_t FlagGranted = 0;         // Meshif has offered the trip: the quest is complete
inline constexpr uint32_t FlagTalkToJerhyn = 3;    // set by Tyrael's portal home, cleared by Jerhyn's line
inline constexpr uint8_t DifficultyCount = 3;

// Meshif takes over Jerhyn's step only while that step is the player's next one. A player who already heard Jerhyn, or whose
// quest is complete, gets stock Meshif.
inline constexpr auto TakesJerhynsStep(uint16_t npcClass, bool granted, bool talkToJerhyn) noexcept -> bool {
	return npcClass == MeshifClass && talkToJerhyn && !granted;
}

}  // namespace pd2::meshifsail
