// Quick Golden Bird Reward (BRODIABLO/Diablo#855): Alkor pays the Potion of Life in the same interaction that accepts the
// Golden Bird, instead of a second click. The decision rules are here so a host check can run them without the game.
#pragma once

#include <cstdint>

namespace pd2::goldenbird {

inline constexpr uint16_t AlkorClass = 0xfe;      // monster class of Alkor
inline constexpr uint16_t TurnInMessage = 0x216;  // the hand-in menu choice
inline constexpr uint16_t ClaimMessage = 0x21a;   // the reward menu choice (the payout)
inline constexpr uint32_t QuestIndex = 0x14;      // the Golden Bird quest record
inline constexpr uint32_t FlagGranted = 0;        // the reward was paid
inline constexpr uint32_t FlagPending = 1;        // the reward is waiting to be claimed
inline constexpr uint8_t DifficultyCount = 3;
inline constexpr uint16_t MeshifClass = 0x108;    // monster class of Meshif
inline constexpr uint16_t TradeMessage = 0x211;   // Meshif: the Jade Figurine for the Golden Bird

inline constexpr auto IsHandIn(uint16_t npcClass, uint16_t message) noexcept -> bool {
	return npcClass == AlkorClass && message == TurnInMessage;
}

// The hand-in is a fresh one when neither flag is set before it runs.
inline constexpr auto CanTurnIn(bool pending, bool granted) noexcept -> bool {
	return !pending && !granted;
}

// After the native hand-in ran: claim only when this interaction made the reward pending. A reward that was already
// pending before stays claimable through the normal dialogue.
inline constexpr auto ShouldClaim(bool freshTurnIn, bool pendingNow, bool grantedNow) noexcept -> bool {
	return freshTurnIn && pendingNow && !grantedNow;
}

// Golden Bird straight to Alkor: run Meshif's trade before Alkor's chooser while the quest is still fresh, so Alkor sees
// the Bird and offers the hand-in. Meshif's native branch needs the figurine, so without one the trade does nothing.
inline constexpr auto ShouldSwapAtAlkor(uint16_t npcClass, bool pending, bool granted) noexcept -> bool {
	return npcClass == AlkorClass && !pending && !granted;
}

}  // namespace pd2::goldenbird
