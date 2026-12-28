// The shared cubemain reader (BRODIABLO/Diablo#1791): a load, a reload, rows of another size, and a refused or missing service.
#include "cube_recipes.h"

#include <cstddef>
#include <cstdio>
#include <cstring>

namespace {

namespace recipes = pd2::cuberecipes;
namespace dt = D2RL::DataTables;
namespace life = D2RL::Lifecycle;

constexpr int Size = d2r::rva::CubeRecordSize;
uint8_t g_rows[3 * Size];
uint32_t g_count = 3, g_rowSize = Size;
auto g_answer = dt::Result::Success;
bool g_services = true;
int g_listeners = 0, g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

auto __cdecl GetTable(const D2RL::PluginContext*, dt::Bank bank, dt::TableId id, dt::TableView* view) noexcept -> dt::Result {
	if (bank < dt::Bank::Classic || bank > dt::Bank::Rotw) {
		return dt::Result::InvalidArgument;  // as the loader answers
	}
	view->rows = g_rows;
	view->rowCount = g_count;
	view->rowSize = g_rowSize;
	return id == dt::TableId::CubeMain ? g_answer : dt::Result::NotFound;
}

auto __cdecl GetRow(const D2RL::PluginContext*, dt::Bank, dt::TableId, uint32_t index, dt::RowView* view) noexcept -> dt::Result {
	view->row = g_rows + index * Size;
	view->rowSize = g_rowSize;
	return index < g_count ? g_answer : dt::Result::NotFound;
}

auto __cdecl Listen(const D2RL::PluginContext*, const life::DataTablesLoadedListener*, life::ListenerHandle* handle) noexcept
	-> life::Result {
	++g_listeners;
	*handle = 1;
	return life::Result::Success;
}

D2RL::DataTableService g_tables {.serviceSize = sizeof(D2RL::DataTableService),
                                 .serviceVersion = D2RL::DataTableService::AbiVersion,
                                 .getTable = GetTable,
                                 .getRow = GetRow};
D2RL::LifecycleService g_lifecycle {};

auto __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept
	-> D2RL::ServiceQueryResult {
	*service = !g_services ? nullptr
	           : id == D2RL::DataTableService::Id ? static_cast<const void*>(&g_tables)
	           : id == D2RL::LifecycleService::Id ? static_cast<const void*>(&g_lifecycle)
	                                              : nullptr;
	return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
}

}  // namespace

int main() {
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	g_lifecycle.serviceSize = sizeof(g_lifecycle);
	g_lifecycle.serviceVersion = D2RL::LifecycleService::AbiVersion;
	g_lifecycle.registerDataTablesLoadedListener = Listen;
	const auto load = [&] { recipes::Copy(&context, nullptr, nullptr); };

	g_services = false;
	Check(!recipes::Bind(&context) && g_listeners == 0, "no service: not bound");
	Check(recipes::Get(3)->Count() == 0 && recipes::Get(3)->Row(0) == nullptr, "no service: no rows");
	Check(recipes::Live(&context, nullptr, 3, 0) == nullptr, "no service: no live row");

	g_services = true;
	Check(recipes::Bind(&context) && recipes::Bind(&context) && g_listeners == 1, "bound once");
	for (int i = 0; i < 3; ++i) {
		g_rows[i * Size] = static_cast<uint8_t>(i + 1);
	}
	load();
	const auto first = recipes::Get(3);
	Check(first->Count() == 3 && first->Row(2)[0] == 3 && first->Row(0) != g_rows, "a load copies every row");
	Check(first->Row(-1) == nullptr && first->Row(3) == nullptr, "no row outside the table");
	Check(recipes::Get(1)->Count() == 3 && recipes::Get(2)->Count() == 3 && recipes::Get(3)->Count() == 3,
	      "every SDK bank is read, Classic to RotW");
	Check(recipes::Get(0)->Count() == 0 && recipes::Get(4)->Count() == 0, "no bank outside the three");
	Check(recipes::Live(&context, &g_tables, 3, 1) == g_rows + Size, "a live row is the game's own");

	g_rows[0] = 9;
	g_count = 2;
	load();
	Check(recipes::Get(3)->Count() == 2 && recipes::Get(3)->Row(0)[0] == 9, "a reload gives the new rows");
	Check(first->Count() == 3 && first->Row(0)[0] == 1, "rows still held stay readable after a reload");

	g_rowSize = Size + 4;
	load();
	Check(recipes::Get(3)->Count() == 0, "another row size: no rows, none of the last load");
	Check(recipes::Live(&context, &g_tables, 3, 0) == nullptr, "another row size: no live row");

	g_rowSize = Size;
	load();
	g_answer = dt::Result::Busy;
	load();
	Check(recipes::Get(1)->Count() == 0 && recipes::Get(3)->Count() == 0, "a refused read: no rows, none of the last load");
	return g_failures == 0 ? 0 : 1;
}
