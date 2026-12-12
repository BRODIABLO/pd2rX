// core-events: the Beacon of Hope's drop rule (BRODIABLO/Diablo#913, Vincent's rule of 2026-12-12), with no engine types so it
// builds on the host. Hell Baal (monstats class 544) in Hell drops one Beacon of Hope when at least one player in the
// game holds none; "holds" counts every item in the player's inventory list (inventory, Cube, personal stash and the
// shared and advanced stash tabs the game loaded with the player). The pickup side is the unique's carry1.
#pragma once

#include <cstdint>

namespace pd2rx::beacon {

inline constexpr int32_t HellBaalClass = 544;    // monstats baalcrab
inline constexpr uint32_t Hell = 2;              // difficulty
inline constexpr int32_t UniqueId = 537;         // uniqueitems "Beacon of Hope", pinned in pd2rx/identities.toml
inline constexpr uint32_t Code = 0x20686f62;     // 'boh ' as ItemCode returns it

constexpr auto IsHellBaal(int32_t monClass, uint32_t difficulty) noexcept -> bool {
	return monClass == HellBaalClass && difficulty == Hell;
}

// players: in-game players seen; holders: those holding at least one Beacon
constexpr auto ShouldDrop(int players, int holders) noexcept -> bool {
	return players > 0 && holders < players;
}

}  // namespace pd2rx::beacon
