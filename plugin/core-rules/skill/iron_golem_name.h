// The name of the Iron Golem's item for the chat line (BRODIABLO/Diablo#2054), read on the host: the SDK names items on a
// client only. A finished runeword is named by its recipe, an identified unique or set item by its row, anything else by its
// base.
// shortcut: a magic, rare or crafted item is named by its base. Upgrade when the SDK names an item in host scope.
#pragma once

#include "iron_golem_item.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/localization.h>

#include <cstdio>
#include <cstring>
#include <string>

namespace pd2rx::golem {

struct NameReader {
	const D2RL::PluginContext* context = nullptr;
	const D2RL::ItemService* items = nullptr;
	const D2RL::DataTableService* tables = nullptr;  // null: an item is named by its base
	const D2RL::LocalizationService* texts = nullptr;

	// Column names are as the game's own column lists spell them: "name" for Runes, whose file says "Name".
	// `runewordRow(runes)` gives the item's row in that Runes table, or -1. 1.4.2's ItemInfo does not say which runeword it is
	template <typename RunewordRow>
	auto NameOf(D2RL::UnitHandle item, RunewordRow runewordRow) const -> std::string {
		namespace it = D2RL::Items;
		namespace dt = D2RL::DataTables;
		it::ItemInfo info {.structSize = it::ItemInfoSize};
		if (items == nullptr || texts == nullptr || item == D2RL::InvalidUnitHandle ||
		    items->getItemInfoForUnit(context, item, &info) != it::Result::Success) {
			return {};
		}
		std::string name;
		if ((info.nativeFlags & it::ItemFlagRuneword) != 0) {
			dt::Bank bank {};
			dt::TableView runes {.structSize = dt::TableViewSize};
			if (tables != nullptr && tables->getUnitBank(context, item, &bank) == dt::Result::Success &&
			    tables->getTable(context, bank, dt::TableId::Runes, &runes) == dt::Result::Success) {
				name = RowText(item, dt::TableId::Runes, "name", runewordRow(runes));
			}
		} else if ((info.stateFlags & it::ItemStateIdentified) != 0) {
			if (info.quality == it::Quality::Unique) {
				name = RowText(item, dt::TableId::UniqueItems, "index", info.qualityRecordId);
			} else if (info.quality == it::Quality::Set) {
				name = RowText(item, dt::TableId::SetItems, "index", info.qualityRecordId);
			}
		}
		if (!name.empty()) {
			return name;
		}
		char code[5] = "";
		std::memcpy(code, &info.code, 4);
		for (int i = 3; i >= 0 && (code[i] == ' ' || code[i] == '\0'); --i) {
			code[i] = '\0';
		}
		return Text(code);
	}

private:
	auto Text(const char* key) const -> std::string {
		char full[80];
		char text[256] = "";
		std::snprintf(full, sizeof(full), "d2r:%s", key);
		return texts->getStringByKey(context, full, text, sizeof(text), nullptr) == D2RL::Localization::Result::Success ? PlainName(text)
		                                                                                                              : std::string();
	}

	// The text whose key is in `column` of that row
	auto RowText(D2RL::UnitHandle item, D2RL::DataTables::TableId table, const char* column, int32_t row) const -> std::string {
		namespace dt = D2RL::DataTables;
		dt::Bank bank {};
		dt::RowView view {.structSize = dt::RowViewSize};
		dt::ColumnInfo info {.structSize = dt::ColumnInfoSize};
		char key[72] = "";
		dt::ColumnValue value {.structSize = dt::ColumnValueSize, .type = dt::ColumnType::Ascii, .textSize = sizeof(key), .text = key};
		if (tables == nullptr || row < 0 || tables->getUnitBank(context, item, &bank) != dt::Result::Success ||
		    tables->getRow(context, bank, table, static_cast<uint32_t>(row), &view) != dt::Result::Success ||
		    tables->getColumnInfo(context, table, column, &info) != dt::Result::Success ||
		    tables->readColumn(context, &view, &info, &value) != dt::Result::Success || key[0] == '\0') {
			return {};
		}
		return Text(key);
	}
};

}  // namespace pd2rx::golem
