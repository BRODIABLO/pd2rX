// The identify shortcut on the host, and its tooltip line (binds/identify.h). A TCP/IP guest asks through binds/transfer.cpp.
#include "identify.h"

#include "log.h"
#include "native_identify.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <vector>

namespace hotkeys::identify {
namespace {
namespace inv = D2RL::Inventory;
namespace shared = D2RL::SharedEvents;
constexpr uint32_t StatQuantity = 70;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::LocalizationService* g_strings = nullptr;
std::string g_hint;

struct Best {
	int rank = 0;
	items::ItemInfo item {};
};

auto Source(D2RL::PlayerHandle player) noexcept -> Best {
	Best best;
	if (g_inventory == nullptr) return best;
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = Sources};
	const auto visit = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
		auto& found = *static_cast<Best*>(user);
		if (const int rank = Rank(*item); rank > found.rank) found = {rank, *item};
		return inv::IterationAction::Continue;
	};
	if (g_inventory->forEachInventoryItem(g_context, player, &filter, visit, &best) != inv::Result::Success) best.rank = 0;
	return best;
}

auto Commit(D2RL::PlayerHandle player, const items::ExistingItemOperation& op) noexcept -> bool {
	const items::ExistingItemTransaction transaction {
	    .structSize = items::ExistingItemTransactionSize, .player = player, .operationCount = 1, .operations = &op};
	items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
	return g_items->executeExistingItemTransaction(g_context, &transaction, &result) == items::Result::Success;
}

// Takes one use off the source. The Almanac costs nothing.
auto Spend(D2RL::PlayerHandle player, const items::ItemInfo& source) noexcept -> bool {
	if (source.code == Almanac) return true;
	if (source.quantity >= 2) {
		items::ExistingItemOperation op {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Debit,
		                                 .item = source.handle};
		op.debit.quantity = 1;
		return Commit(player, op);
	}
	if (source.code == Scroll) {
		return g_items->destroyItem(g_context, player, source.handle, items::SocketedItemPolicy::RejectIfNotEmpty) == items::Result::Success;
	}
	// A tome's last charge: a debit must leave a positive count and D2R keeps an empty tome, so the count is set to 0. The move
	// onto its own cell makes the client draw it.
	if (g_stats->setStat(g_context, source.unit, StatQuantity, 0, 0) != D2RL::Stats::Result::Success) return false;
	items::ExistingItemOperation op {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Move,
	                                 .item = source.handle};
	op.move.destination = {.structSize = items::ItemDestinationSize, .container = source.container, .placement = items::Placement::Exact,
	                       .x = static_cast<uint32_t>(source.x), .y = static_cast<uint32_t>(source.y)};
	if (!Commit(player, op)) plog::Warn("hotkeys: the tome is empty; the client shows it after the tome's next move");
	return true;
}

struct Sweep {
	uint32_t id, code;
	D2RL::UnitHandle clicked = D2RL::InvalidUnitHandle;
	std::vector<D2RL::UnitHandle> rest {};  // the inventory and Cube, for the Almanac
};

// The chord as the footer's line, for an item that it would identify now
void __cdecl AddHint(const D2RL::PluginContext* context, shared::ItemTooltipEvent* event, void*) noexcept {
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (event == nullptr || g_hint.size() + 1 > event->capacity || g_items->getItemInfo(context, event->item, &info) != items::Result::Success ||
	    !Target(info) || g_inventory->getLocalPlayer(context, &player) != inv::Result::Success || !HasSource(player)) return;
	std::memcpy(event->text, g_hint.c_str(), g_hint.size() + 1);
	event->length = static_cast<uint32_t>(g_hint.size());
}

// D2R's "Ctrl + Right Click to Drop" on the grids where that click no longer drops
void __cdecl HideDrop(const D2RL::PluginContext* context, shared::ItemTooltipEditEvent* event, void*) noexcept {
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (event == nullptr || event->part != shared::ItemTooltipEditPart::ActionFooter ||
	    g_items->getItemInfo(context, event->item, &info) != items::Result::Success || (items::ContainerBit(info.container) & Targets) == 0) return;
	char drop[256] {};
	if (g_strings->getStringByKey(context, "d2r:InventoryItemTooltipAppenderDrop", drop, sizeof drop, nullptr) != D2RL::Localization::Result::Success) return;
	try {
		const std::string_view before {event->text, event->length};
		const std::string after = Without(before, drop);
		if (after.size() == before.size()) return;
		if (Plain(after).empty()) {
			event->remove = 1;
		} else if (after.size() + 1 <= event->replacementCapacity) {
			std::memcpy(event->replacement, after.c_str(), after.size() + 1);
			event->replacementLength = static_cast<uint32_t>(after.size());
		}
	} catch (...) {
	}
}
}  // namespace

bool HasSource(D2RL::PlayerHandle player) noexcept { return Source(player).rank != 0; }

bool Run(D2RL::PlayerHandle player, uint32_t id, uint32_t code) noexcept {
	if (g_inventory == nullptr) return false;
	try {
		Sweep sweep {.id = id, .code = code};
		const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = Targets};
		const auto visit = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
			auto& found = *static_cast<Sweep*>(user);
			if (!Target(*item)) return inv::IterationAction::Continue;
			if (item->runtimeId == found.id && item->code == found.code) found.clicked = item->unit;
			else if (item->container == C::Inventory || item->container == C::Cube) found.rest.push_back(item->unit);
			return inv::IterationAction::Continue;
		};
		if (g_inventory->forEachInventoryItem(g_context, player, &filter, visit, &sweep) != inv::Result::Success ||
		    sweep.clicked == D2RL::InvalidUnitHandle) return false;
		const Best source = Source(player);
		if (source.rank == 0) return false;
		std::vector<D2RL::UnitHandle> targets {sweep.clicked};
		if (source.item.code == Almanac) targets.insert(targets.end(), sweep.rest.begin(), sweep.rest.end());
		// identify first, so a failure never costs the player a scroll or a charge
		const size_t done = native_identify::Identify(g_context, g_units, g_items, player, targets);
		if (done != targets.size()) plog::Warn("hotkeys: identified %zu of %zu items", done, targets.size());
		if (done == 0) return false;
		if (!Spend(player, source.item)) {
			plog::Warn("hotkeys: the %s that identified an item could not be spent", source.item.code == Scroll ? "scroll" : "tome's charge");
		}
		return true;
	} catch (...) {
		return false;
	}
}

bool Install(const D2RL::PluginContext* context) noexcept {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::InventoryService* inventory = nullptr;
	g_context = context;
	if (context->QueryService(&inventory) != Ok || !D2RL::HasInventoryServiceField(inventory, D2RL::InventoryServiceRequiredSize) ||
	    context->QueryService(&g_items) != Ok || !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceUnitReadsFieldEnd) ||
	    context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
	    context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceSetStatFieldEnd) ||
	    d2r::sig::IdentifyItem.state != sigscan::State::Ok) return false;
	g_inventory = inventory;  // last: without it nothing is a source
	return true;
}

bool ShowHint(const D2RL::PluginContext* context, std::string chord, bool hideDrop) noexcept {
	const D2RL::SharedEventService* events = nullptr;
	if (g_inventory == nullptr || context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd)) return false;
	g_hint = Hint(chord);
	const shared::ItemTooltipListener add {.structSize = shared::ItemTooltipListenerSize, .region = shared::ItemTooltipRegion::ActionFooter,
	                                       .position = shared::ItemTooltipPosition::Bottom, .callback = AddHint};
	shared::ListenerHandle handle = shared::InvalidHandle;
	if (events->registerItemTooltipListener(context, &add, &handle) != shared::Result::Success) return false;
	if (!hideDrop) return true;
	const shared::ItemTooltipEditListener edit {.structSize = shared::ItemTooltipEditListenerSize,
	                                            .flags = shared::ItemTooltipEditIncludeNamedParts, .callback = HideDrop};
	return context->QueryService(&g_strings) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasLocalizationServiceField(g_strings, D2RL::LocalizationServiceRequiredSize) &&
	       events->registerItemTooltipEditListener(context, &edit, &handle) == shared::Result::Success;
}
}  // namespace hotkeys::identify
