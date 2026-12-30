// The Demonic Cube and splash upgrade rows are switched on as the tables load (BRODIABLO/Diablo#1594): every bank, only
// the rows of the asked op, and nothing at all without the columns.
#include "../core-rules/splash_cube/row_switch.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <iterator>

namespace {

namespace dt = D2RL::DataTables;

struct Row {
	uint8_t enabled, op;
};
constexpr Row Shipped[] = {{1, 0}, {0, 31}, {0, 32}, {0, 0}, {0, 31}};
Row g_rows[3][std::size(Shipped)];
bool g_columns = true;
int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Reset() {
	for (auto& bank : g_rows) {
		std::copy(std::begin(Shipped), std::end(Shipped), bank);
	}
}

auto GetTable(const D2RL::PluginContext*, dt::Bank bank, dt::TableId id, dt::TableView* view) noexcept -> dt::Result {
	if (id != dt::TableId::CubeMain || bank < dt::Bank::Classic || bank > dt::Bank::Rotw) {
		return dt::Result::InvalidArgument;
	}
	view->rowCount = static_cast<uint32_t>(std::size(Shipped));
	return dt::Result::Success;
}
auto GetRow(const D2RL::PluginContext*, dt::Bank bank, dt::TableId, uint32_t index, dt::RowView* view) noexcept -> dt::Result {
	view->row = &g_rows[static_cast<uint32_t>(bank) - 1][index];
	return dt::Result::Success;
}
auto GetColumn(const D2RL::PluginContext*, dt::TableId, const char* name, dt::ColumnInfo* info) noexcept -> dt::Result {
	if (!g_columns) {
		return dt::Result::Unsupported;
	}
	info->offset = name[0] == 'o' ? offsetof(Row, op) : offsetof(Row, enabled);
	return dt::Result::Success;
}
auto Read(const D2RL::PluginContext*, const dt::RowView* row, const dt::ColumnInfo* column, dt::ColumnValue* value) noexcept
    -> dt::Result {
	value->integer = static_cast<const uint8_t*>(row->row)[column->offset];
	return dt::Result::Success;
}
auto Write(const D2RL::PluginContext*, const dt::RowView* row, const dt::ColumnInfo* column, const dt::ColumnValue* value) noexcept
    -> dt::Result {
	const_cast<uint8_t*>(static_cast<const uint8_t*>(row->row))[column->offset] = static_cast<uint8_t>(value->integer);
	return dt::Result::Success;
}

auto EnabledIs(int op, int want) -> bool {
	for (const auto& bank : g_rows) {
		for (const Row& row : bank) {
			if (row.op == op && row.enabled != want) {
				return false;
			}
		}
	}
	return true;
}

}  // namespace

int main() {
	const D2RL::DataTableService service {.serviceSize = sizeof(D2RL::DataTableService),
	                                      .serviceVersion = D2RL::DataTableService::AbiVersion,
	                                      .getTable = GetTable,
	                                      .getRow = GetRow,
	                                      .getColumnInfo = GetColumn,
	                                      .readColumn = Read,
	                                      .writeColumn = Write};
	Reset();
	Check(pd2rx::rowswitch::SwitchOn(nullptr, &service, 31) == 6, "two reroll rows in each of three banks");
	Check(EnabledIs(31, 1), "every op-31 row is on");
	Check(EnabledIs(32, 0), "op-32 rows stay off until asked");
	Check(g_rows[0][0].enabled == 1 && g_rows[0][3].enabled == 0, "rows without an op keep their switch");
	Check(pd2rx::rowswitch::SwitchOn(nullptr, &service, 32) == 3 && EnabledIs(32, 1), "one splash row in each bank");
	Reset();
	g_columns = false;
	Check(pd2rx::rowswitch::SwitchOn(nullptr, &service, 31) == -1 && EnabledIs(31, 0), "no columns: nothing written");
	return g_failures == 0 ? 0 : 1;
}
