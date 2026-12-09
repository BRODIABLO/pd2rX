// core-ui: pd2rX (BRODIABLO/Diablo#857): Equipped Item to Cube's rules, with no engine types so a host check covers them
// (plugin/tests/equip_cube_check.cpp). cube_moves/equipped_to_cube.cpp hooks D2R with them.
#pragma once

#include <cstdint>

namespace pd2rx::equip_cube {

constexpr uint8_t InventoryTransfer = 0x54, EquippedTransfer = 0x58;
constexpr uint32_t CubePage = 3, Self = 0xffffffff;

// bodylocs.txt: 1 head .. 10 gloves; 0 is none, and the weapon-swap slots (11, 12) are not clicked as body slots
constexpr auto IsBodySlot(uint32_t slot) noexcept -> bool { return slot > 0 && slot < 11; }

// The click moves the item only with Ctrl alone held and the inventory padlock off (the padlock keeps body slots put, #1578)
constexpr auto Triggers(bool ctrl, bool alt, bool shift, bool locked) noexcept -> bool { return ctrl && !alt && !shift && !locked; }

// A command the 21-byte sender is about to send. While the hook's own move runs (`rewriteSlot` non-zero), D2R's inventory
// transfer to the Cube page becomes the equipped transfer from that body slot; every other command goes out unchanged.
struct Command {
	uint8_t opcode;
	uint32_t item, target, a, page, placement;
};
constexpr auto Rewrite(Command c, uint32_t rewriteSlot) noexcept -> Command {
	if (rewriteSlot == 0 || c.opcode != InventoryTransfer || c.page != CubePage) return c;
	return {EquippedTransfer, c.item, Self, rewriteSlot, c.page, c.placement};
}

}  // namespace pd2rx::equip_cube
