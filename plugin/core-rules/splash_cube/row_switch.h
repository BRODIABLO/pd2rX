// core-rules: switches cube rows on that ship switched off, as the tables load (BRODIABLO/Diablo#1594). The PluginSDK's table
// service is the only dependency, so a host check covers it (plugin/tests/cube_row_switch_check.cpp).
#pragma once

#include <D2RLPlugin/data_tables.h>

namespace pd2rx::rowswitch {

namespace tables = D2RL::DataTables;

inline constexpr uint32_t TableEditServiceEnd = D2RL::DataTableServiceWriteColumnFieldEnd;  // the last function used here

// Sets `enabled` on every cubemain row whose `op` is `op`, in all three table banks. Only a table edit callback may call
// it. Returns the rows switched on, or -1 when D2RLoader does not give the two columns.
inline auto SwitchOn(const D2RL::PluginContext* context, const D2RL::DataTableService* service, int64_t op) noexcept -> int {
	constexpr auto Ok = tables::Result::Success;
	constexpr auto Cube = tables::TableId::CubeMain;
	tables::ColumnInfo opColumn {.structSize = tables::ColumnInfoSize}, enabled {.structSize = tables::ColumnInfoSize};
	if (service->getColumnInfo(context, Cube, "op", &opColumn) != Ok ||
	    service->getColumnInfo(context, Cube, "enabled", &enabled) != Ok) {
		return -1;
	}
	int count = 0;
	for (const auto bank : {tables::Bank::Classic, tables::Bank::Lod, tables::Bank::Rotw}) {
		tables::TableView view {.structSize = tables::TableViewSize};
		if (service->getTable(context, bank, Cube, &view) != Ok) {
			continue;
		}
		for (uint32_t i = 0; i < view.rowCount; ++i) {
			tables::RowView row {.structSize = tables::RowViewSize};
			tables::ColumnValue value {.structSize = tables::ColumnValueSize, .type = opColumn.type};
			if (service->getRow(context, bank, Cube, i, &row) != Ok ||
			    service->readColumn(context, &row, &opColumn, &value) != Ok || value.integer != op) {
				continue;
			}
			const tables::ColumnValue on {.structSize = tables::ColumnValueSize, .type = enabled.type, .integer = 1};
			count += service->writeColumn(context, &row, &enabled, &on) == Ok ? 1 : 0;
		}
	}
	return count;
}

}  // namespace pd2rx::rowswitch
