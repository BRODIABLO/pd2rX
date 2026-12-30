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

// A source as the log names it
auto Name(const items::ItemInfo& source) noexcept -> const char* {
	return source.code == Tome ? "tome" : source.container == C::Belt ? "belt scroll" : "scroll";
}

auto Said(items::Result result, const items::ItemInfo& source, const char* step) noexcept -> bool {
	if (result == items::Result::Success) return true;
	plog::Warn("hotkeys: identify could not %s the %s (result %u)", step, Name(source), static_cast<uint32_t>(result));
	return false;
}

auto Commit(D2RL::PlayerHandle player, const items::ExistingItemOperation& op) noexcept -> items::Result {
	const items::ExistingItemTransaction transaction {
	    .structSize = items::ExistingItemTransactionSize, .player = player, .operationCount = 1, .operations = &op};
	items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
	return g_items->executeExistingItemTransaction(g_context, &transaction, &result);
}

auto Place(D2RL::PlayerHandle player, D2RL::ItemHandle item, items::ItemPlace place) noexcept -> items::Result {
	place.structSize = items::ItemPlaceSize;
	if (g_units->handleFromPlayer(g_context, player, &place.owner) != D2RL::Units::Result::Success) return items::Result::StaleHandle;
	items::ExistingItemOperation op {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Place, .item = item};
	op.place = place;
	return Commit(player, op);
}

auto Slot(const items::ItemInfo& source) noexcept -> items::ItemPlace {
	return {.container = C::Belt, .placement = items::Placement::Exact, .x = static_cast<uint32_t>(source.x)};
}

auto Cell(const items::ItemInfo& source) noexcept -> items::ItemDestination {
	return {.structSize = items::ItemDestinationSize, .container = source.container, .placement = items::Placement::Exact,
	        .x = static_cast<uint32_t>(source.x), .y = static_cast<uint32_t>(source.y)};
}

// A debit must leave a positive count and D2R keeps an empty tome, so its last charge is a stat write. The move onto its own
// cell makes the client draw it.
auto SetCharges(D2RL::PlayerHandle player, const items::ItemInfo& tome, int32_t count) noexcept -> bool {
	if (g_stats->setStat(g_context, tome.unit, StatQuantity, 0, count) != D2RL::Stats::Result::Success) {
		return Said(items::Result::Unavailable, tome, "set the charges of");
	}
	items::ExistingItemOperation op {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Move,
	                                 .item = tome.handle};
	op.move.destination = Cell(tome);
	Said(Commit(player, op), tome, "redraw");
	return true;
}

// Takes one use off the source, or changes nothing. The Almanac costs nothing.
auto Spend(D2RL::PlayerHandle player, const items::ItemInfo& source) noexcept -> bool {
	if (source.code == Almanac) return true;
	if (source.quantity >= 2) {
		items::ExistingItemOperation op {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Debit,
		                                 .item = source.handle};
		op.debit.quantity = 1;
		return Said(Commit(player, op), source, "debit");
	}
	if (source.code == Tome) return SetCharges(player, source, 0);
	// destroyItem refuses a belt item, so the scroll goes through the cursor, which needs no free cell
	const bool belt = source.container == C::Belt;
	if (belt && !Said(Place(player, source.handle, {.container = C::Cursor}), source, "take")) return false;
	if (Said(g_items->destroyItem(g_context, player, source.handle, items::SocketedItemPolicy::RejectIfNotEmpty), source, "spend")) return true;
	if (belt) Said(Place(player, source.handle, Slot(source)), source, "put back");  // else it stays on the cursor
	return false;
}

// Gives back what Spend took
void Refund(D2RL::PlayerHandle player, const items::ItemInfo& source) noexcept {
	if (source.code == Almanac) return;
	if (source.code == Tome && source.quantity == 1) {
		SetCharges(player, source, 1);
		return;
	}
	if (source.quantity >= 2) {
		const items::ItemEdit edit {.structSize = items::ItemEditSize, .fields = items::EditFieldBit(items::EditField::Quantity),
		                            .quantity = static_cast<uint32_t>(source.quantity)};
		Said(g_items->editItem(g_context, player, source.handle, &edit), source, "give back a use of");
		return;
	}
	const bool belt = source.container == C::Belt;
	const items::ItemCreateSpec spec {
	    .structSize = items::ItemCreateSpecSize, .code = Scroll, .quality = items::Quality::Normal, .qualityRecordId = items::RandomQualityRecord,
	    .itemLevel = 1, .quantity = items::DefaultValue, .durability = items::DefaultValue, .stateFlags = items::ItemStateIdentified,
	    .destination = belt ? items::ItemDestination {.structSize = items::ItemDestinationSize, .container = C::Cursor} : Cell(source)};
	D2RL::ItemHandle made = D2RL::InvalidItemHandle;
	if (Said(g_items->createItem(g_context, player, &spec, &made), source, "give back") && belt) {
		Said(Place(player, made, Slot(source)), source, "put back");  // else it stays on the cursor
	}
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
		return Pay([&] { return Spend(player, source.item); },
		           [&] {
			           const size_t done = native_identify::Identify(g_context, g_units, g_items, player, targets);
			           if (done != targets.size()) plog::Warn("hotkeys: identified %zu of %zu items", done, targets.size());
			           return done != 0;
		           },
		           [&] { Refund(player, source.item); });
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
