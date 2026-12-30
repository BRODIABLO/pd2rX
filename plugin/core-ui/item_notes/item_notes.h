// core-ui: what the item notes read of the tables and of one item, for the ground and vendor tags (BRODIABLO/Diablo#1539).
#pragma once

#include "item_notes/facts.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>

namespace pd2rx::item_notes {

// Whether the tables are read and the services are there; false without the itemnotes part
auto Ready() noexcept -> bool;

// The item's facts, stats included. UI thread. May throw std::bad_alloc.
auto ReadFacts(const D2RL::PluginContext* context, D2RL::ItemHandle item, D2RL::UnitHandle unit, const D2RL::Items::ItemInfo& info)
	-> Facts;

// The affix level the item has after a craft by a character of `level`, 0 when no craft row takes it. UI thread.
auto CraftedAffixLevel(const D2RL::PluginContext* context, D2RL::UnitHandle unit, const Facts& facts, int level) noexcept -> int;

}  // namespace pd2rx::item_notes
