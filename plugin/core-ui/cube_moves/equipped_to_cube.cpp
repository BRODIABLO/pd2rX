// pd2rX (BRODIABLO/Diablo#857): Ctrl + left click on an equipped item with the Cube open moves it into the Cube, ported from
// RuffnecKk's Equipped Item to Cube 1.0.4 (plugin-dev/equipped-item-to-cube in the Diablo workspace).
//
// The SDK moves no equipped item (ExistingItemOperation rejects Equipment), and its item events cover no body slot, so this
// part hooks D2R natively, as the donor did. Addresses are the captured image's:
// - the equipped-slot click handler (0x2cacf0: controller, event) resolves the hovered player (its call at +0x11), the
//   player's inventory (+0x29) and the item in the controller's body slot (controller +0x5d8, its call at +0x37). With Ctrl
//   alone down and the inventory padlock off, the item the local player's (checked through the SDK by unit id) and D2R's own Cube quick-move test (0x15a280:
//   Cube panel open, item fits) passing, the hook runs D2R's quick move to the Cube (0x15f8b0: item, player, page 3, 0, 1,
//   &placement) instead of the click;
// - that move sends the inventory transfer command (opcode 0x54, page 3) through the 21-byte command sender (0xec820). While
//   the hook's move runs, the sender rewrites it as the equipped transfer (0x58: item, self 0xffffffff, body slot, page,
//   placement), so the server takes the item off the body slot and puts it in the Cube.
// Any other click, or a failed move, is D2R's own.
#include "../../core-events/part_registry.h"
#include "equip_cube.h"
#include "../inventory_lock.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"
#include "sig_hook.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <initializer_list>

namespace equipped_to_cube {

namespace {

namespace items = D2RL::Items;
using namespace pd2rx::equip_cube;

constexpr size_t BodySlotField = 0x5d8;  // the controller's body slot (the handler's `mov edx, [rbx+0x5d8]`)


using ClickFn = void (*)(void*, void*) noexcept;
using SendFn = void (*)(uint8_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) noexcept;
using HoveredFn = void* (*)(void*) noexcept;
using InventoryFn = void* (*)(void*, const char*, int) noexcept;
using EquippedFn = void* (*)(void*, uint32_t) noexcept;
using CanCubeFn = bool (*)(void*) noexcept;
struct Placement {
	uint32_t x, y;
	uint8_t valid, pad[3];
};
using TransferFn = bool (*)(void*, void*, uint8_t, uint8_t, uint8_t, Placement*) noexcept;
using KeyFn = int (*)(int) noexcept;

ClickFn g_click = nullptr;
SendFn g_send = nullptr;
HoveredFn g_hovered = nullptr;
InventoryFn g_inventoryOf = nullptr;
EquippedFn g_equipped = nullptr;
CanCubeFn g_canCube = nullptr;
TransferFn g_transfer = nullptr;
KeyFn g_key = nullptr;
const D2RL::PluginContext* g_context = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;

thread_local uint32_t t_rewriteSlot = 0;  // non-zero while the hook's own move runs on this thread
std::atomic<uint32_t> g_moved {0};
std::atomic<uint32_t> g_refused {0};

void Send(uint8_t opcode, uint32_t item, uint32_t target, uint32_t a, uint32_t page, uint32_t placement) noexcept {
	const Command c = Rewrite({opcode, item, target, a, page, placement}, t_rewriteSlot);
	g_send(c.opcode, c.item, c.target, c.a, c.page, c.placement);
}

// True when `item` is the local player's own item in that body slot (an inspected player's never is)
auto LocalItem(void* item, uint32_t slot) noexcept -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle handle = D2RL::InvalidItemHandle;
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	return g_inventory->getLocalPlayer(g_context, &player) == D2RL::Inventory::Result::Success &&
	       g_inventory->getEquippedItem(g_context, player, static_cast<int32_t>(slot), &handle) == D2RL::Inventory::Result::Success &&
	       g_items->getItemInfo(g_context, handle, &info) == items::Result::Success &&
	       info.runtimeId == d2r::At<uint32_t>(item, d2r::rva::UnitIdField);
}

void Click(void* controller, void* event) noexcept {
	if (controller != nullptr && Triggers(g_key(VK_CONTROL) != 0, g_key(VK_MENU) != 0, g_key(VK_SHIFT) != 0, inventory_lock::IsLocked())) {
		const uint32_t slot = d2r::At<uint32_t>(controller, BodySlotField);
		void* player = IsBodySlot(slot) ? g_hovered(controller) : nullptr;
		void* inventory = player != nullptr ? g_inventoryOf(player, __FILE__, __LINE__) : nullptr;
		void* item = inventory != nullptr ? g_equipped(inventory, slot) : nullptr;
		if (item != nullptr && LocalItem(item, slot) && g_canCube(item)) {
			Placement placement {};
			t_rewriteSlot = slot;
			const bool moved = g_transfer(item, player, static_cast<uint8_t>(CubePage), 0, 1, &placement);
			t_rewriteSlot = 0;
			if (moved) {
				++g_moved;
				return;
			}
			++g_refused;
		}
	}
	g_click(controller, event);
}

auto BytesAre(uint64_t address, size_t at, std::initializer_list<uint8_t> bytes) noexcept -> bool {
	const auto* p = reinterpret_cast<const uint8_t*>(address) + at;
	size_t i = 0;
	for (const uint8_t b : bytes) if (p[i++] != b) return false;
	return true;
}

auto CallTarget(uint64_t fn, size_t at) noexcept -> uint64_t {
	return fn + at + 5 + *reinterpret_cast<const int32_t*>(fn + at + 1);
}

auto Find(const D2RL::PluginContext* context, const char* pattern) noexcept -> uint64_t {
	uint64_t rva = 0;
	return sigscan::ScanUnique(context->exeBase, pattern, 0, &rva) == 1 ? context->exeBase + rva : 0;
}

constexpr const char* ClickSig = "48 89 54 24 10 53 55 57 41 55 48 83 ec 78 48 8b d9 e8 ?? ?? ?? ?? 41 b8 1a 01 00 00 48 8d 15";
constexpr uint8_t ClickEntry[] = {0x48, 0x89, 0x54, 0x24, 0x10, 0x53, 0x55, 0x57, 0x41, 0x55, 0x48, 0x83, 0xec, 0x78};
constexpr const char* SendSig = "48 83 ec 48 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 38 8b 44 24 70 89 44 24 2d 8b 44 24 78 88";
constexpr uint8_t SendEntry[] = {0x48, 0x83, 0xec, 0x48};

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	if (context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize) ||
	    context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (an inventory or item service is missing)");
		return;
	}
	const uint64_t click = Find(context, ClickSig);
	// the handler's calls: hovered player (+0x11, rcx = controller), inventory (+0x22 file/line, +0x29), body slot and item (+0x2e, +0x37)
	if (click == 0 || !BytesAre(click, 0x11, {0xe8}) || !BytesAre(click, 0x16, {0x41, 0xb8}) || !BytesAre(click, 0x29, {0xe8}) ||
	    !BytesAre(click, 0x2e, {0x8b, 0x93, 0xd8, 0x05, 0x00, 0x00, 0x48, 0x8b, 0xc8, 0xe8})) {
		std::snprintf(report, size, "FAILED (equipped-slot click handler not found or changed)");
		return;
	}
	g_hovered = reinterpret_cast<HoveredFn>(CallTarget(click, 0x11));
	g_inventoryOf = reinterpret_cast<InventoryFn>(CallTarget(click, 0x29));
	g_equipped = reinterpret_cast<EquippedFn>(CallTarget(click, 0x37));
	g_canCube = reinterpret_cast<CanCubeFn>(Find(context, "40 53 48 83 ec 20 48 8b d9 b9 19 00 00 00 e8 ?? ?? ?? ?? 84 c0 75 17 b9 18 00 00 00 e8"));
	g_transfer = reinterpret_cast<TransferFn>(Find(context, "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8d ac 24 08 ff ff ff 48 81 ec f8 01 00 00 48 8b 05 "
	                                                        "?? ?? ?? ?? 48 33 c4 48 89 85 e0 00 00 00 4c 8b b5 68 01 00 00 45 33 ed"));
	g_key = reinterpret_cast<KeyFn>(Find(context, "48 83 ec 28 ff 15 ?? ?? ?? ?? c1 e8 0f"));
	if (g_canCube == nullptr || g_transfer == nullptr || g_key == nullptr) {
		std::snprintf(report, size, "FAILED (Cube quick-move, transfer or key-state function not found)");
		return;
	}
	// the sender first: the click hook's move must never run without the rewrite
	if (!sigscan::HookBySignature(context, "CommandSend21", SendSig, 0, SendEntry, sizeof SendEntry, Send, &g_send)) {
		std::snprintf(report, size, "FAILED (command sender hook refused)");
		return;
	}
	if (!sigscan::HookBySignature(context, "EquippedClick", ClickSig, 0, ClickEntry, sizeof ClickEntry, Click, &g_click)) {
		std::snprintf(report, size, "FAILED (equipped-slot click hook refused; the sender hook stays and passes every command through)");
		return;
	}
	std::snprintf(report, size, "Ctrl + click on an equipped item moves it into an open Cube");
}

void State(const parts::Part&, char* out, size_t size) noexcept {
	std::snprintf(out, size, "moved %u, refused %u", g_moved.load(), g_refused.load());
}

PartReg g_part(36, "equipcube", Install, {}, State);  // pd2rX (#857): Ctrl + click an equipped item into an open Cube; native hooks

}  // namespace

}  // namespace equipped_to_cube
