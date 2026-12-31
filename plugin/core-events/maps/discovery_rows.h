// The unique and set rows the drop rule reads, through the DataTable service (BRODIABLO/Diablo#2052).
#pragma once

#include "discovery_drop.h"

#include <D2RLPlugin/api.h>

namespace grail {

// The rows of one drop: both columns are looked up once. Anything the service does not give, or a code column that is not
// a Code, makes them unreadable, and the drop stays silent.
class BaseRows {
public:
	BaseRows(const D2RL::DataTableService& tables, const D2RL::PluginContext* context, D2RL::DataTables::Bank bank,
	         int category) noexcept
		: tables_(tables), context_(context), bank_(bank), category_(category) {
		readable_ = find(category_ == 0 ? "code" : "item", code_) && code_.type == D2RL::DataTables::ColumnType::Code &&
		            find("rarity", rarity_);
	}

	bool readable() const noexcept { return readable_; }

	BaseRow read(int record) noexcept {
		namespace dt = D2RL::DataTables;
		if (!readable_) return {};
		readable_ = false;
		dt::RowView row{.structSize = dt::RowViewSize};
		if (tables_.getRow(context_, bank_, table(), static_cast<uint32_t>(record), &row) != dt::Result::Success) return {};
		dt::ColumnValue code{}, rarity{};
		if (!cell(row, code_, code) || !cell(row, rarity_, rarity)) return {};
		readable_ = true;
		return {code.code, static_cast<uint32_t>(rarity.integer)};
	}

private:
	D2RL::DataTables::TableId table() const noexcept {
		return category_ == 0 ? D2RL::DataTables::TableId::UniqueItems : D2RL::DataTables::TableId::SetItems;
	}
	bool find(const char* column, D2RL::DataTables::ColumnInfo& info) noexcept {
		namespace dt = D2RL::DataTables;
		info.structSize = dt::ColumnInfoSize;
		return tables_.getColumnInfo(context_, table(), column, &info) == dt::Result::Success;
	}
	bool cell(const D2RL::DataTables::RowView& row, const D2RL::DataTables::ColumnInfo& info,
	          D2RL::DataTables::ColumnValue& value) noexcept {
		namespace dt = D2RL::DataTables;
		value = {.structSize = dt::ColumnValueSize, .type = info.type};
		return tables_.readColumn(context_, &row, &info, &value) == dt::Result::Success;
	}

	const D2RL::DataTableService& tables_;
	const D2RL::PluginContext* context_;
	D2RL::DataTables::Bank bank_;
	int category_;
	D2RL::DataTables::ColumnInfo code_{};
	D2RL::DataTables::ColumnInfo rarity_{};
	bool readable_ = false;
};

}  // namespace grail
