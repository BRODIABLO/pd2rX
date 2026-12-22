// core-rules: who Corpsefire's death moves to splash tier 1 (BRODIABLO/Diablo#1359). No engine types, so a host check
// covers it (plugin/tests/splash_unlock_check.cpp); the listener that applies it is listener.h beside this file.
#pragma once

#include "splash_ladder.h"

#include <cstdint>

namespace pd2rx::splash {

inline constexpr uint16_t CorpsefireRow = 40;          // superuniques.txt `Corpsefire`, hcIdx 40
inline constexpr int32_t DenOfEvilLevel = 8;           // levels.txt Id
inline constexpr uint8_t SuperUniqueTypeFlag = 0x02;   // UnitData type flags; his minions carry 0x10, not this

constexpr auto IsCorpsefire(uint8_t typeFlags, uint16_t superUniqueRow) noexcept -> bool {
	return (typeFlags & SuperUniqueTypeFlag) != 0 && superUniqueRow == CorpsefireRow;
}

enum class Unlock {
	Grant,    // a T0 player in the Den of Evil: goes to T1
	Keep,     // in the Den, at T1 or above: the tier stays
	Outside,  // not in the Den: the tier stays
};

// What Corpsefire's death does for one player. The killer plays no part.
constexpr auto CorpsefireUnlock(int32_t playerLevelId, int32_t tier, int32_t characterLevel) noexcept -> Unlock {
	if (playerLevelId != DenOfEvilLevel) {
		return Unlock::Outside;
	}
	return CanUpgrade(Clamp(tier), characterLevel, 1) == Upgrade::Allowed ? Unlock::Grant : Unlock::Keep;
}

// Whether the deferred tier job still writes: the host game it finds at its update is the one Corpsefire died in. A
// session change in between leaves every tier alone.
constexpr auto JobStillApplies(bool hostFound, uint16_t hostId, uint32_t deathGameId) noexcept -> bool {
	return hostFound && hostId == deathGameId;
}

}  // namespace pd2rx::splash
