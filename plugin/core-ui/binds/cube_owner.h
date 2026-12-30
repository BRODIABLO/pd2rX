// core-ui: whether a player owns a Horadric Cube, asked before anything is sent into the Cube (BRODIABLO/Diablo#1792).
// The Cube's grid is the player's own, so without a Cube to open it a stack sent there cannot be reached. A Cube counts
// in the backpack or the personal stash, where a right click opens it. A shared stash tab refuses a Cube, so that place
// never matches.
#pragma once

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>

namespace pd2::cube_owner {

namespace items = D2RL::Items;

constexpr uint32_t Places = items::ContainerBit(items::ItemContainer::Inventory) | items::ContainerBit(items::ItemContainer::PersonalStash) |
                            items::ContainerBit(items::ItemContainer::SharedStash);

constexpr bool IsOwnedCube(const items::ItemInfo& item) noexcept {
	return item.code == items::MakeItemCode('b', 'o', 'x', ' ') && (Places & items::ContainerBit(item.container)) != 0;
}

// UI or game thread. False when the inventory cannot be read: the stack then stays where it is.
inline bool Owned(const D2RL::PluginContext* context, const D2RL::InventoryService* inventory, D2RL::PlayerHandle player) noexcept {
	const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize, .containerMask = Places};
	bool owned = false;
	const auto visit = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
		if (!IsOwnedCube(*item)) return D2RL::Inventory::IterationAction::Continue;
		*static_cast<bool*>(user) = true;
		return D2RL::Inventory::IterationAction::Stop;
	};
	return inventory != nullptr && inventory->forEachInventoryItem(context, player, &filter, visit, &owned) == D2RL::Inventory::Result::Success &&
	       owned;
}

}  // namespace pd2::cube_owner
