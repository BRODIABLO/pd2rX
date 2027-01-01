// The drop rule's row reads (BRODIABLO/Diablo#2052): both columns are looked up once per drop, and a code column that is
// not a Code leaves the rows unreadable.
#include "maps/discovery_rows.h"

#include <cstdio>
#include <string_view>

namespace {

namespace tables = D2RL::DataTables;

int g_failures = 0, g_lookups = 0;
tables::ColumnType g_codeType = tables::ColumnType::Code;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

D2RL::DataTableService Service() {
	D2RL::DataTableService service{};
	service.getColumnInfo = [](const D2RL::PluginContext*, tables::TableId, const char* name, tables::ColumnInfo* info) noexcept {
		++g_lookups;
		info->type = std::string_view(name) == "rarity" ? tables::ColumnType::UInt16 : g_codeType;
		info->offset = std::string_view(name) == "rarity" ? 1 : 0;
		return tables::Result::Success;
	};
	service.getRow = [](const D2RL::PluginContext*, tables::Bank, tables::TableId, uint32_t, tables::RowView*) noexcept {
		return tables::Result::Success;
	};
	service.readColumn = [](const D2RL::PluginContext*, const tables::RowView*, const tables::ColumnInfo* column,
	                        tables::ColumnValue* value) noexcept {
		if (column->offset) value->integer = 7;
		else if (value->type == tables::ColumnType::Code) value->code = 0x20726175;  // "uar "
		return tables::Result::Success;
	};
	return service;
}

}  // namespace

int main() {
	const auto service = Service();
	for (int category = 0; category < 2; ++category) {
		g_lookups = 0;
		grail::BaseRows rows(service, nullptr, tables::Bank::Rotw, category);
		bool read = true;
		for (int record = 0; record < 5; ++record) {
			const auto row = rows.read(record);
			read = read && row.code == 0x20726175 && row.rarity == 7;
		}
		Check(read && rows.readable(), "the base code and rarity are read");
		Check(g_lookups == 2, "both columns are looked up once per drop");
	}
	g_codeType = tables::ColumnType::Ascii;
	grail::BaseRows rows(service, nullptr, tables::Bank::Rotw, 0);
	rows.read(0);
	Check(!rows.readable(), "a code column that is not a Code is refused");
	return g_failures ? 1 : 0;
}
