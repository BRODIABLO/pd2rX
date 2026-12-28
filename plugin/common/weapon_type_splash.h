// core-rules, core-ui: the splash radius a unit has for the types of its weapon, read through the PluginSDK: inc_splash_radius on the item type
// layers the weapon matches (PD2's 0x10381720 with stat 478). The masteries' passive stats sit on their passiveitype's
// layer (One Hand Mastery 1han, Two Hand Mastery 2han); those two layers also look at the other hand (hand_layers.h). Melee splash (host copy) and the panels' splash line (client copy)
// use the same sum (BRODIABLO/Diablo#1414).
#pragma once

#include "hand_layers.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <cstdint>
#include <cstring>

namespace pd2rx::splash {

inline constexpr uint32_t RadiusStat = 531;  // itemstatcost inc_splash_radius
inline constexpr int32_t TypeRow2han = 120, TypeRow1han = 122;  // itemtypes.txt rows

struct TypeReads {
	const D2RL::PluginContext* context;
	const D2RL::StatService* stats;
	const D2RL::ItemService* items;
	const D2RL::DataTableService* tables;
};

// The code of an ItemTypes row: the row starts with it, and the lookup by that code must give the same row back.
inline auto TypeCode(const TypeReads& sdk, D2RL::DataTables::Bank bank, uint32_t type, uint32_t* code) noexcept -> bool {
	namespace dt = D2RL::DataTables;
	dt::RowView row {.structSize = dt::RowViewSize}, same {.structSize = dt::RowViewSize};
	if (sdk.tables->getRow(sdk.context, bank, dt::TableId::ItemTypes, type, &row) != dt::Result::Success ||
	    row.row == nullptr || row.rowSize < sizeof(*code)) {
		return false;
	}
	std::memcpy(code, row.row, sizeof(*code));
	return sdk.tables->findRowByCode(sdk.context, bank, dt::TableId::ItemTypes, *code, &same) == dt::Result::Success &&
	       same.rowIndex == type;
}

// The table pads a short code with spaces, isItemOfType with zero bytes.
inline auto TypeFourCC(uint32_t code) noexcept -> D2RL::Inventory::ItemTypeFourCC {
	D2RL::Inventory::ItemTypeFourCC type {};
	std::memcpy(type.value, &code, sizeof(type.value));
	for (int i = 3; i > 0 && type.value[i] == ' '; --i) {
		type.value[i] = 0;
	}
	return type;
}

inline auto WeaponTypeSplash(const TypeReads& sdk, D2RL::DataTables::Bank bank, D2RL::UnitHandle unit,
                             D2RL::UnitHandle weapon, const pd2::hand_layers::Hands& hands) noexcept -> int32_t {
	struct Sum {
		const TypeReads* sdk;
		D2RL::DataTables::Bank bank;
		D2RL::UnitHandle weapon;
		const pd2::hand_layers::Hands* hands;
		int32_t value;
	} sum {&sdk, bank, weapon, &hands, 0};
	if (weapon == D2RL::InvalidUnitHandle) {
		return 0;
	}
	const auto visit = [](const D2RL::PluginContext* context, const D2RL::Stats::StatEntry* entry, void* user) noexcept {
		auto& out = *static_cast<Sum*>(user);
		uint32_t code = 0;
		bool matches = false;
		// layer 0 is the stat's own
		if (entry->statId == RadiusStat && entry->layer != 0 && TypeCode(*out.sdk, out.bank, entry->layer, &code) &&
		    out.sdk->items->isItemOfType(context, out.weapon, TypeFourCC(code), &matches) == D2RL::Items::Result::Success) {
			using pd2::hand_layers::Layer;
			const auto layer = entry->layer == TypeRow2han   ? Layer::TwoHand
			                   : entry->layer == TypeRow1han ? Layer::OneHand
			                                                 : Layer::Other;
			out.value += pd2::hand_layers::Counts(layer, matches, *out.hands) ? entry->value : 0;
		}
		return D2RL::Units::Visit::Continue;
	};
	sdk.stats->forEachStat(sdk.context, unit, D2RL::Stats::ValueKind::Effective, visit, &sum, nullptr);
	return sum.value;
}

}  // namespace pd2rx::splash
