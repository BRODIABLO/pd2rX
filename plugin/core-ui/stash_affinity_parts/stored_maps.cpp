// The stored copies of one map for the Maps tab's grid (common/map_ui.inc, BRODIABLO/Diablo#1709). UI thread, host and
// guest alike: both read their own client's shared stash. It moves nothing and keeps no handle.
#include "shared.h"
#include "map_grid.h"

#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

namespace stash_affinity {

namespace {

constexpr uint32_t StatCorrupted = 413;  // as corruption_marks.cpp
constexpr uint32_t StatUberTier = 370;   // uber_difficulty, as core-events/uber_entry.cpp

// An item's stat; 0 when it has none or it cannot be read
auto Stat(D2RL::ItemHandle item, uint32_t stat) noexcept -> int32_t {
	struct Services {
		const D2RL::UnitService* units = nullptr;
		const D2RL::StatService* stats = nullptr;
	};
	static const Services services = [] {
		Services out;
		if (g_context->QueryService(&out.units) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasUnitServiceField(out.units, D2RL::UnitServiceHandleFromItemFieldEnd) ||
		    g_context->QueryService(&out.stats) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasStatServiceField(out.stats, D2RL::StatServiceSetStatFieldEnd)) out = {};
		return out;
	}();
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	int32_t value = 0;
	return services.stats != nullptr && services.units->handleFromItem(g_context, item, &unit) == D2RL::Units::Result::Success &&
	               services.stats->readStat(g_context, unit, stat, 0, D2RL::Stats::ValueKind::Effective, &value) ==
	                   D2RL::Stats::Result::Success
	           ? value
	           : 0;
}

constexpr D2RL::Inventory::ItemFilter SharedOnly {.structSize = D2RL::Inventory::ItemFilterSize,
                                                  .containerMask = items::ContainerBit(C::SharedStash)};

struct TierReading {
	int slot;
	int32_t tier = -1;
};

auto ReadTier(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto& reading = *static_cast<TierReading*>(user);
	if (map_slots::index(item->code) != reading.slot ||
	    !map_slots::belongs(reading.slot, item->sharedStashPage, item->x, item->y)) return D2RL::Inventory::IterationAction::Continue;
	reading.tier = Stat(item->handle, StatUberTier);
	return D2RL::Inventory::IterationAction::Stop;
}

struct Reading {
	int slot;
	map_grid::List* out;
};

auto Read(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto& reading = *static_cast<Reading*>(user);
	if (map_slots::index(item->code) != reading.slot ||
	    !map_slots::belongs(reading.slot, item->sharedStashPage, item->x, item->y)) return D2RL::Inventory::IterationAction::Continue;
	const int32_t count = map_slots::individual(reading.slot) ? 1 : Quantity(item->handle);
	reading.out->add({.item = item->runtimeId,
	                  .units = count > 0 ? count : 1,
	                  .place = map_slots::withdrawalOrder(item->sharedStashPage, item->x, item->y),
	                  .kind = map_grid::kindOf(static_cast<uint32_t>(item->quality), Stat(item->handle, StatCorrupted) != 0),
	                  .identified = (item->stateFlags & items::ItemStateIdentified) != 0});
	return D2RL::Inventory::IterationAction::Continue;
}

auto CountOne(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto& tally = *static_cast<StoredTally*>(user);
	const int id = map_slots::index(item->code);
	if (id == 0) return D2RL::Inventory::IterationAction::Continue;
	const int32_t count = map_slots::individual(id) ? 1 : Quantity(item->handle);
	++tally.items[id];
	tally.units[id] += count > 0 ? count : 1;
	return D2RL::Inventory::IterationAction::Continue;
}

}  // namespace

bool ReadStoredMaps(int slot, map_grid::List& out) noexcept {
	out.count = 0;
	D2RL::PlayerHandle player {};
	Reading reading {slot, &out};
	if (g_inventory == nullptr || slot < 1 || slot > 40 ||
	    g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success ||
	    g_inventory->forEachInventoryItem(g_context, player, &SharedOnly, Read, &reading) != D2RL::Inventory::Result::Success) return false;
	out.sort();
	return true;
}

int32_t StoredTier(int slot) noexcept {
	D2RL::PlayerHandle player {};
	TierReading reading {slot};
	if (g_inventory == nullptr || g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success ||
	    g_inventory->forEachInventoryItem(g_context, player, &SharedOnly, ReadTier, &reading) != D2RL::Inventory::Result::Success) return -1;
	return reading.tier;
}

bool TallyStored(StoredTally& out) noexcept {
	out = {};
	D2RL::PlayerHandle player {};
	return g_inventory != nullptr && g_inventory->getLocalPlayer(g_context, &player) == D2RL::Inventory::Result::Success &&
	       g_inventory->forEachInventoryItem(g_context, player, &SharedOnly, CountOne, &out) == D2RL::Inventory::Result::Success;
}

}  // namespace stash_affinity
