// core-events: the Beacon of Hope's drop rule and pickup block (BRODIABLO/Diablo#913, Vincent's rule of 2026-12-12 and his
// decision that the rule includes the shared stash), with no engine types so it builds on the host. Hell Baal (monstats
// class 544) in Hell drops one Beacon of Hope when at least one player in the game holds none, and a player who holds one
// cannot pick another up. "Holds" counts everything InventoryService lists for the player: the inventory, Cube, personal
// stash and cursor, and every shared stash tab. The unique's carry1 still refuses a second Beacon in the inventory.
#pragma once

#include <cstdint>
#include <cstring>

namespace pd2rx::beacon {

inline constexpr int32_t HellBaalClass = 544;    // monstats baalcrab
inline constexpr uint32_t Hell = 2;              // difficulty
inline constexpr int32_t UniqueId = 537;         // uniqueitems "Beacon of Hope", pinned in pd2rx/identities.toml
inline constexpr uint32_t Code = 0x20686f62;     // 'boh ' as ItemCode returns it
inline constexpr const char* TreasureClass = "pd2rX Beacon";  // treasureclassex: one Beacon, no NoDrop

constexpr auto IsHellBaal(int32_t monClass, uint32_t difficulty) noexcept -> bool {
	return monClass == HellBaalClass && difficulty == Hell;
}

// players: in-game players seen; holders: those holding at least one Beacon; unread: those whose items could not all be
// read. A drop needs one player known to hold none, so an unread player never earns one (no duplicate on a misread).
constexpr auto ShouldDrop(int players, int holders, int unread = 0) noexcept -> bool {
	return players > 0 && players - holders - unread > 0;
}

// The player credited with the drop, chosen while the players are walked in order: `current` is the choice so far (-1 for
// none). The first living player wins; a dead one is kept only while no living one is found, so a drop is never lost.
constexpr auto Credited(int current, int index, bool living, bool currentLiving) noexcept -> int {
	return current < 0 || (living && !currentLiving) ? index : current;
}

// Client command 0x16, pick up from the ground: exactly 17 bytes, the item's unit id at +1 (the server callback requires
// the size; known-rvas.json D2GAME_PACKETCALLBACK_Rcv0x16_PickItemOnGround). Anything else is not read.
inline constexpr uint8_t PickupOpcode = 0x16;
inline constexpr uint32_t PickupSize = 17;

inline auto PickupItemId(const uint8_t* bytes, uint32_t size, uint32_t* id) noexcept -> bool {
	if (bytes == nullptr || id == nullptr || size != PickupSize || bytes[0] != PickupOpcode) {
		return false;
	}
	std::memcpy(id, bytes + 1, sizeof *id);
	return true;
}

// The pickup is refused only for a Beacon, and only when the picker is known to hold one already
constexpr auto ShouldRefusePickup(uint32_t itemCode, int held) noexcept -> bool {
	return itemCode == Code && held > 0;
}

}  // namespace pd2rx::beacon
