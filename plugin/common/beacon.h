// core-events: the Beacon of Hope's drop rule and pickup block (BRODIABLO/Diablo#913, Vincent's rule of 2026-12-12 and his
// decision that the rule includes the shared stash), with no engine types so it builds on the host. Hell Baal (monstats
// class 544) in Hell drops one Beacon of Hope when at least one player in the game holds none, and a player who holds one
// cannot pick another up. "Holds" counts the player's own item list (inventory, Cube, personal stash, cursor) and every
// shared stash tab: D2R keeps each shared tab, and the RotW advanced stash, as an owner unit of its own, listed on the
// player's inventory (ForEachPageOwner). The unique's carry1 still refuses a second Beacon in the inventory.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pd2rx::beacon {

inline constexpr int32_t HellBaalClass = 544;    // monstats baalcrab
inline constexpr uint32_t Hell = 2;              // difficulty
inline constexpr int32_t UniqueId = 537;         // uniqueitems "Beacon of Hope", pinned in pd2rx/identities.toml
inline constexpr uint32_t Code = 0x20686f62;     // 'boh ' as ItemCode returns it

constexpr auto IsHellBaal(int32_t monClass, uint32_t difficulty) noexcept -> bool {
	return monClass == HellBaalClass && difficulty == Hell;
}

// players: in-game players seen; holders: those holding at least one Beacon; unread: those whose shared tabs could not be
// read. A drop needs one player known to hold none, so an unread player never earns one (no duplicate on a misread).
constexpr auto ShouldDrop(int players, int holders, int unread = 0) noexcept -> bool {
	return players > 0 && players - holders - unread > 0;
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

// The player's page owners: the inventory (magic 0x1020304) lists them at +0x68 in tab order, each node {owner unit id +0,
// remove-only +8, RotW advanced stash +0xa, next +0x10} (inventory_lock.cpp SharedPageOf, stash_stacks.cpp TabOwnerId).
inline constexpr uint32_t InventoryMagic = 0x1020304;
inline constexpr size_t OwnersAt = 0x68, NodeAdvanced = 0x0a, NodeNext = 0x10;
inline constexpr int MaxOwners = 64;

struct PageOwner {
	uint32_t id;
	bool advanced;
};

// Calls visit(PageOwner) for each node; returns the node count, or -1 when `inventory` is not an inventory or the list
// runs past MaxOwners (the caller then treats the player's tabs as unread).
template <class Visit>
auto ForEachPageOwner(const uint8_t* inventory, Visit&& visit) noexcept -> int {
	uint32_t magic = 0;
	if (inventory == nullptr || (std::memcpy(&magic, inventory, sizeof magic), magic != InventoryMagic)) {
		return -1;
	}
	const uint8_t* node = nullptr;
	std::memcpy(&node, inventory + OwnersAt, sizeof node);
	int count = 0;
	for (; node != nullptr; ++count) {
		if (count >= MaxOwners) {
			return -1;
		}
		PageOwner owner {};
		std::memcpy(&owner.id, node, sizeof owner.id);
		owner.advanced = node[NodeAdvanced] != 0;
		visit(owner);
		std::memcpy(&node, node + NodeNext, sizeof node);
	}
	return count;
}

}  // namespace pd2rx::beacon
