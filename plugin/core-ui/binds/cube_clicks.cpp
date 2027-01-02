// Emptying the Horadric Cube on the host, and the tooltip lines of the Cube's shortcuts (binds/cube_clicks.h).
#include "cube_clicks.h"

#include "stash_upgrade.h"
#include "../inventory_lock.h"
#include "cube_owner.h"
#include "log.h"
#include "pd2_engine.h"
#include "receipt.h"

#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/shared_events.h>

#include <windows.h>

#include <array>
#include <cstring>

namespace hotkeys::cube_clicks {
namespace {
namespace inv = D2RL::Inventory;
namespace shared = D2RL::SharedEvents;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::LocalizationService* g_strings = nullptr;
Bind g_bind {};

// The Cube's grid has 16 cells, so it never holds more items
struct Inside {
	std::array<items::ItemInfo, 16> item;
	size_t count;
};

auto Read(D2RL::PlayerHandle player) noexcept -> Inside {
	Inside inside {};
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = items::ContainerBit(C::Cube)};
	const auto visit = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
		auto& out = *static_cast<Inside*>(user);
		if (item->container == C::Cube && out.count < out.item.size()) out.item[out.count++] = *item;
		return inv::IterationAction::Continue;
	};
	if (g_inventory == nullptr || g_inventory->forEachInventoryItem(g_context, player, &filter, visit, &inside) != inv::Result::Success) inside.count = 0;
	return inside;
}

// The item by its id, with the handle of this moment: an earlier move may have made the listed one stale
auto Fresh(D2RL::PlayerHandle player, uint32_t id, C where, items::ItemInfo* out) noexcept -> bool {
	struct Want {
		uint32_t id;
		C where;
		items::ItemInfo* out;
		bool found;
	} want {id, where, out, false};
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = items::ContainerBit(where)};
	const auto visit = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
		auto& w = *static_cast<Want*>(user);
		if (item->runtimeId != w.id || item->container != w.where) return inv::IterationAction::Continue;
		*w.out = *item;
		w.found = true;
		return inv::IterationAction::Stop;
	};
	return g_inventory != nullptr && g_inventory->forEachInventoryItem(g_context, player, &filter, visit, &want) == inv::Result::Success && want.found;
}

// The Cube bind would move this item now
auto WouldGoIn(D2RL::PlayerHandle player, const items::ItemInfo& item) noexcept -> bool {
	if (!g_bind.on || !CanGoIn(item) || BeltTakes(item, g_bind.mods, g_bind.right, BeltLoaded())) return false;
	if (item.container == C::Inventory && item.y >= d2r::CharmFirstRow && inventory_lock::IsLocked() && !item_moves::MayDropLocked(item)) return false;
	if (item.container != C::Inventory && item_moves::Guest() && !binds::CanStage(item)) return false;
	return pd2::cube_owner::Owned(g_context, g_inventory, player) && item_moves::Fits(item, C::Cube);
}

void __cdecl AddLine(const D2RL::PluginContext* context, shared::ItemTooltipEvent* event, void*) noexcept {
	items::ItemInfo item {.structSize = items::ItemInfoSize};
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (event == nullptr || g_items->getItemInfo(context, event->item, &item) != items::Result::Success ||
	    g_inventory->getLocalPlayer(context, &player) != inv::Result::Success) return;
	try {
		std::string line;
		if (item_moves::InTab(item)) {
			const std::string what = stash_upgrade::What(item);
			if (!what.empty()) line = Line("Shift + Right Click", what);
		} else if (IsCube(item) && CanEmpty(player)) line = Line("Shift + Right Click", "Empty");
		else if (WouldGoIn(player, item)) line = Line(g_bind.chord, "Move to Cube");
		if (line.empty() || line.size() + 1 > event->capacity) return;
		std::memcpy(event->text, line.c_str(), line.size() + 1);
		event->length = static_cast<uint32_t>(line.size());
	} catch (...) {
	}
}

// D2R writes its own "to Move to Cube" line by rules of its own: with a Gems, Materials or Runes tab open, not with the Cube open.
// The edit sees the whole footer, ours included, so the text tells which lines are there. Where Ctrl + Shift + left click is ours
// or Merc Belt's and does not move the item to the Cube, D2R's line goes too.
void __cdecl KeepOne(const D2RL::PluginContext* context, shared::ItemTooltipEditEvent* event, void*) noexcept {
	items::ItemInfo item {.structSize = items::ItemInfoSize};
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (event == nullptr || event->part != shared::ItemTooltipEditPart::ActionFooter ||
	    g_items->getItemInfo(context, event->item, &item) != items::Result::Success || !CanGoIn(item) ||
	    g_inventory->getLocalPlayer(context, &player) != inv::Result::Success) return;
	constexpr uint32_t CtrlShift = ModifierBit(Modifier::Control) | ModifierBit(Modifier::Shift);
	const bool works = WouldGoIn(player, item);
	if (!works && !(g_bind.on && IsBeltClick(g_bind.mods, g_bind.right)) && !BeltTakes(item, CtrlShift, false, BeltLoaded())) return;
	char format[256] {};
	if (g_strings->getStringByKey(context, "d2r:InventoryItemTooltipAppenderMoveCube", format, sizeof format, nullptr) != D2RL::Localization::Result::Success) return;
	try {
		const std::string_view before {event->text, event->length};
		const std::string after = OneCubeLine(before, format, Line(g_bind.chord, "Move to Cube"), works);
		if (after.size() == before.size()) return;
		if (after.empty()) {
			event->remove = 1;
		} else if (after.size() + 1 <= event->replacementCapacity) {
			std::memcpy(event->replacement, after.c_str(), after.size() + 1);
			event->replacementLength = static_cast<uint32_t>(after.size());
		}
	} catch (...) {
	}
}
}  // namespace

bool BeltLoaded() noexcept { return GetModuleHandleW(L"d2rl-ruffneckk-merc-belt.dll") != nullptr; }

bool CanEmpty(D2RL::PlayerHandle player) noexcept {
	const Inside inside = Read(player);
	for (size_t i = 0; i < inside.count; ++i) {
		if (item_moves::Fits(inside.item[i], C::Inventory)) return true;
	}
	return false;
}

int Empty(D2RL::PlayerHandle player, uint32_t cubeId, C from) noexcept {
	items::ItemInfo item {};
	if (!Fresh(player, cubeId, from, &item) || !IsCube(item)) return 0;
	const Inside inside = Read(player);
	int moved = 0;
	for (size_t i = 0; i < inside.count; ++i) {
		if (!Fresh(player, inside.item[i].runtimeId, C::Cube, &item)) continue;
		items::ExistingItemOperation op {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Move, .item = item.handle};
		op.move.destination = {.structSize = items::ItemDestinationSize, .container = C::Inventory, .placement = items::Placement::Automatic};
		const items::ExistingItemTransaction transaction {
		    .structSize = items::ExistingItemTransactionSize, .player = player, .operationCount = 1, .operations = &op};
		items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
		// a refused one stays inside; a smaller one after it may still fit
		if (g_items->executeExistingItemTransaction(g_context, &transaction, &result) == items::Result::Success) ++moved;
	}
	if (item_moves::MayLog()) plog::Info("item move: Cube emptied: %d of %zu items to the backpack", moved, inside.count);
	return moved;
}

bool Install(const D2RL::PluginContext* context, const D2RL::InventoryService* inventory, const D2RL::ItemService* service, const Bind& bind) noexcept {
	g_context = context;
	g_inventory = inventory;
	g_items = service;
	g_bind = bind;
	const D2RL::SharedEventService* events = nullptr;
	if (context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd)) return false;
	const shared::ItemTooltipListener add {.structSize = shared::ItemTooltipListenerSize, .region = shared::ItemTooltipRegion::ActionFooter,
	                                       .position = shared::ItemTooltipPosition::Bottom, .callback = AddLine};
	shared::ListenerHandle handle = shared::InvalidHandle;
	if (events->registerItemTooltipListener(context, &add, &handle) != shared::Result::Success) return false;
	const shared::ItemTooltipEditListener edit {.structSize = shared::ItemTooltipEditListenerSize,
	                                            .flags = shared::ItemTooltipEditIncludeNamedParts, .callback = KeepOne};
	if (context->QueryService(&g_strings) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLocalizationServiceField(g_strings, D2RL::LocalizationServiceRequiredSize) ||
	    events->registerItemTooltipEditListener(context, &edit, &handle) != shared::Result::Success) {
		plog::Warn("hotkeys: D2R's own line to the Cube stays beside ours (no tooltip edit or string service)");
	}
	return true;
}
}  // namespace hotkeys::cube_clicks
