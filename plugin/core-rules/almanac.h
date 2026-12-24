// The Horadric Almanac's identify-all (almanac.cpp): a wrapper of client command 0x26, use an item (#945, BRODIABLO/Diablo#1575).
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace almanac {

inline constexpr uint32_t Code = D2RL::Items::MakeItemCode("rid");
// D2R's use-item handler (0x4f40c0) reads the used item's unit id at +0xa and the last of its item places up to +0x24.
inline constexpr uint32_t UseItemIdAt = 0xa, UseItemSize = 0x24;

inline auto UsedItemId(const uint8_t* bytes, uint32_t size, uint32_t* id) noexcept -> bool {
	if (bytes == nullptr || id == nullptr || size != UseItemSize || bytes[0] != D2RL::ClientCommands::UseItemOpcode) {
		return false;
	}
	std::memcpy(id, bytes + UseItemIdAt, sizeof *id);
	return true;
}

// PD2 identifies the inventory and the Cube, and leaves the stash, worn and belt items.
constexpr auto IsTarget(const D2RL::Items::ItemInfo& item) noexcept -> bool {
	using D2RL::Items::ItemContainer;
	return (item.container == ItemContainer::Inventory || item.container == ItemContainer::Cube) &&
	       (item.stateFlags & D2RL::Items::ItemStateIdentified) == 0;
}

}  // namespace almanac

// Wraps the use command; `report` gets one entry. Returns 1 when it is live.
auto InstallAlmanac(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
auto AlmanacCounters(char* out, size_t size) noexcept -> void;
