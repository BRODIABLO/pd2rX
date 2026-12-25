// pd2rX (BRODIABLO/Diablo#1416, #1578): runs PD2's skill and missile functions through PluginSDK's GameFunction service.
//
// From D2RLoader 1.4.2 the game reads the loader's own copy of eight function tables (srvst, srvdo, cltst, cltdo and
// missiles' srvdo, srvhit, cltdo, clthit), so nothing here writes D2R's tables. The rules hand their functions over in memory
// (Replace), between two parts:
//   "sdktables" (before every rule)    checks that D2R's stock functions are where the rules read them, and points the eight
//                                      signatures there;
//   "sdkfunctions" (after every rule)  registers each function with the service and binds it to every row of the mod's txt
//                                      that names its number.
// Skills.txt ItemEffect / ItemCltEffect and srvprgfunc1-3 / cltprgfunc1-3 index the do tables too, and no binding reaches
// them. A function those cells name is also bound to a passive skill's empty do cell (a carrier). The loader writes its
// numbers into the bound cells after the table edit listeners, so OnTablesLoaded works on the finished tables: it learns
// each bound function's number, writes it into the cells that name the function, and empties the carriers.
// ItemEffect 188 and ItemCltEffect 117 name empty slots on purpose: the dispatcher then makes the skill's own missile. The
// loader zeroes such a cell, and D2R asserts on ItemEffect 0 when an item casts the skill, so the number is put back.
// Missiles' srvdmg has no service kind; 1.4.2 still reads D2R's own table for it, so skill_functions.cpp writes its slots.
#include "sdk_functions.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/game_functions.h>
#include <D2RLPlugin/lifecycle.h>

#include "image_gate.h"
#include "log.h"
#include "../missile_functions.h"
#include "part_registry.h"
#include "../skill/common.h"
#include "../skill/registry.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <vector>

namespace sdk_functions {
namespace {

namespace gf = D2RL::GameFunctions;
namespace dt = D2RL::DataTables;

enum Column : uint8_t { srvstfunc, srvdofunc, cltstfunc, cltdofunc, pSrvDoFunc, pSrvHitFunc, pCltDoFunc, pCltHitFunc, ColumnCount };

struct TableInfo {
	const pd2r::skills::Table* table;
	sigscan::Entry* entry;
	uint64_t rva;  // D2R's own table. Fixed on purpose: the loader took it out of the code, so `entry` finds the loader's copy
	gf::FunctionKind kind;
};
const TableInfo Tables[ColumnCount] = {
	{&pd2r::skills::SrvSt, &d2r::sig::SrvStTable, d2r::rva::SrvStTable, gf::FunctionKind::HostSkillStart},
	{&pd2r::skills::SrvDo, &d2r::sig::SrvDoTable, d2r::rva::SrvDoTable, gf::FunctionKind::HostSkillDo},
	{&pd2r::skills::CltSt, &d2r::sig::CltStTable, d2r::rva::CltStTable, gf::FunctionKind::ClientSkillStart},
	{&pd2r::skills::CltDo, &d2r::sig::CltDoTable, d2r::rva::CltDoTable, gf::FunctionKind::ClientSkillDo},
	{&pd2r::skills::MissileSrvDo, &d2r::sig::MissileSrvDoTable, d2r::rva::MissileSrvDoTable, gf::FunctionKind::HostMissileDo},
	{&pd2r::skills::MissileSrvHit, &d2r::sig::MissileSrvHitTable, d2r::rva::MissileSrvHitTable, gf::FunctionKind::HostMissileHit},
	{&pd2r::skills::MissileCltDo, &d2r::sig::MissileCltDoTable, d2r::rva::MissileCltDoTable, gf::FunctionKind::ClientMissileDo},
	{&pd2r::skills::MissileCltHit, &d2r::sig::MissileCltHitTable, d2r::rva::MissileCltHitTable, gf::FunctionKind::ClientMissileHit},
};

struct Row {
	Column column;
	int number;
	const char* key;
};
constexpr Row Rows[] = {
#define FUNCTION_ROW(column, number, key) {column, number, key},
#include "function_rows.inc"
#undef FUNCTION_ROW
};

struct OverrideCell {
	Column table;
	const char* cell;
	int number;
	const char* key;
};
constexpr OverrideCell Overrides[] = {
#define FUNCTION_ROW(column, number, key)
#define OVERRIDE_CELL(table, cell, number, key) {table, cell, number, key},
#include "function_rows.inc"
#undef OVERRIDE_CELL
#undef FUNCTION_ROW
};

// Passive skills with empty function cells: nothing casts them, so their do cells can carry a number.
constexpr const char* Carriers[] = {"Blade Mastery", "Axe Mastery", "Mace Mastery", "Pole Arm Mastery", "Throwing Mastery",
                                    "Spear Mastery", "Fire Mastery", "Cold Mastery"};

struct Bound {
	Column table;
	int number;
	const char* row;
	bool carrier;
};
constexpr dt::Bank Banks[2] = {dt::Bank::Lod, dt::Bank::Rotw};  // Classic shares LoD's rows
std::vector<Bound> g_bound;  // filled while the plugin loads
// The skills.txt srvdofunc number by the loader's number, 0 where it has none; written at table load, outside games.
std::vector<int16_t> g_srvDoNumbers;
const D2RL::DataTableService* g_dataTables = nullptr;

const D2RL::GameFunctionService* g_service = nullptr;
// The rules' functions by slot, 0 where the slot is D2R's; empty while the column's table is not checked. Written while the
// plugin loads, read-only after.
std::vector<uint64_t> g_ours[ColumnCount];
bool g_closed = false;  // set once the functions are registered: Replace refuses after that
std::deque<uint64_t> g_functions;  // the callbacks' userData; a deque keeps each address stable
const D2RL::PluginContext* g_context = nullptr;
thread_local const gf::MissileCall* t_clientStep = nullptr;  // the client missile step running on this thread
thread_local const gf::MissileCall* t_hostHit = nullptr;     // the host missile hit running on this thread

// The rules' functions of `table`, or null when that table has no service kind, is not checked or is shorter
auto Ours(const sigscan::Entry& table, int slot) noexcept -> uint64_t* {
	for (int c = 0; c < ColumnCount; ++c) {
		if (Tables[c].entry == &table) {
			return slot >= 0 && static_cast<size_t>(slot) < g_ours[c].size() ? &g_ours[c][static_cast<size_t>(slot)] : nullptr;
		}
	}
	return nullptr;
}

template <typename Fn>
auto Function(void* userData) noexcept -> Fn {
	return reinterpret_cast<Fn>(*static_cast<const uint64_t*>(userData));
}

auto __cdecl RunSkill(const D2RL::PluginContext*, const gf::SkillCall* call, void* userData) noexcept -> gf::CallResult {
	if (call == nullptr || call->structSize < gf::SkillCallNativeFieldEnd || call->nativeCaster == nullptr) {
		return 0;
	}
	auto* caster = reinterpret_cast<d2r::Unit*>(call->nativeCaster);
	const auto skill = static_cast<int32_t>(call->skillId);
	if (call->kind == gf::FunctionKind::HostSkillStart || call->kind == gf::FunctionKind::HostSkillDo) {
		return static_cast<gf::CallResult>(
			Function<SrvDoFn>(userData)(reinterpret_cast<d2r::Game*>(call->nativeGame), caster, skill, call->level));
	}
	return static_cast<gf::CallResult>(Function<pd2r::skills::CltDoFn>(userData)(caster, skill, call->level));
}

auto __cdecl RunMissile(const D2RL::PluginContext*, const gf::MissileCall* call, void* userData) noexcept -> gf::CallResult {
	if (call == nullptr || call->structSize < gf::MissileCallNativeFieldEnd || call->nativeMissile == nullptr) {
		return 0;
	}
	auto* game = reinterpret_cast<d2r::Game*>(call->nativeGame);
	auto* missile = reinterpret_cast<d2r::Unit*>(call->nativeMissile);
	auto* hit = reinterpret_cast<d2r::Unit*>(call->nativeTarget);
	switch (call->kind) {
	case gf::FunctionKind::HostMissileDo:
		return static_cast<gf::CallResult>(Function<MissileSrvDoFn>(userData)(game, missile));
	case gf::FunctionKind::HostMissileHit: {
		const gf::MissileCall* outer = t_hostHit;
		t_hostHit = call;
		const auto result = static_cast<gf::CallResult>(Function<MissileSrvHitFn>(userData)(game, missile, hit));
		t_hostHit = outer;
		return result;
	}
	case gf::FunctionKind::ClientMissileHit:
		return static_cast<gf::CallResult>(Function<MissileCltHitFn>(userData)(missile, hit));
	case gf::FunctionKind::ClientMissileDo: {
		const gf::MissileCall* outer = t_clientStep;
		t_clientStep = call;
		Function<MissileCltDoFn>(userData)(missile, 0.0F);
		t_clientStep = outer;
		return 0;
	}
	default:
		return 0;
	}
}

auto Register(const D2RL::PluginContext* context, const TableInfo& info, int slot, uint64_t function,
              gf::FunctionHandle* handle) noexcept -> gf::Result {
	char name[64];
	std::snprintf(name, sizeof(name), "%s-%d", info.table->name, slot);
	void* userData = &g_functions.emplace_back(function);
	if (info.kind >= gf::FunctionKind::HostMissileDo) {
		const gf::MissileFunctionRegistration registration {.structSize = gf::MissileFunctionRegistrationSize,
		                                                    .kind = info.kind,
		                                                    .name = name,
		                                                    .callback = RunMissile,
		                                                    .userData = userData};
		return g_service->registerMissileFunction(context, &registration, handle);
	}
	const gf::SkillFunctionRegistration registration {.structSize = gf::SkillFunctionRegistrationSize,
	                                                  .kind = info.kind,
	                                                  .name = name,
	                                                  .callback = RunSkill,
	                                                  .userData = userData};
	return g_service->registerSkillFunction(context, &registration, handle);
}

// The compiled cell of a skills or missiles row, or null
auto CellAt(dt::Bank bank, Column table, const char* rowName, const char* column) noexcept -> int16_t* {
	const dt::TableId id = table >= pSrvDoFunc ? dt::TableId::Missiles : dt::TableId::Skills;
	dt::RowView row {.structSize = dt::RowViewSize};
	dt::ColumnInfo info {.structSize = dt::ColumnInfoSize};
	if (g_dataTables->findRowByName(g_context, bank, id, rowName, &row) != dt::Result::Success || row.row == nullptr ||
	    g_dataTables->getColumnInfo(g_context, id, column, &info) != dt::Result::Success || info.size != sizeof(int16_t) ||
	    info.offset + sizeof(int16_t) > row.rowSize) {
		return nullptr;
	}
	return reinterpret_cast<int16_t*>(static_cast<uint8_t*>(const_cast<void*>(row.row)) + info.offset);
}

// writeColumn only works in a table edit listener, which runs before the loader fills in its numbers.
auto WriteCell(int16_t* cell, int16_t value) noexcept -> bool {
	DWORD old = 0;
	if (cell == nullptr || VirtualProtect(cell, sizeof(value), PAGE_READWRITE, &old) == 0) {
		return false;
	}
	std::memcpy(cell, &value, sizeof(value));
	DWORD ignored = 0;
	return VirtualProtect(cell, sizeof(value), old, &ignored) != 0;
}

// Remembers which skills.txt srvdofunc the loader's `number` stands for; false when it already stands for another
auto Learn(int16_t number, int txt) noexcept -> bool {
	const auto at = static_cast<size_t>(number);
	if (at >= g_srvDoNumbers.size()) {
		g_srvDoNumbers.resize(at + 1, 0);
	}
	if (g_srvDoNumbers[at] != 0 && g_srvDoNumbers[at] != txt) {
		return false;
	}
	g_srvDoNumbers[at] = static_cast<int16_t>(txt);
	return true;
}

// After each table load, before the rules' own listeners (this one registers first).
void __cdecl OnTablesLoaded(const D2RL::PluginContext*, const D2RL::Lifecycle::DataTablesLoadedEvent*, void*) noexcept {
	int numbered = 0, cells = 0, written = 0, empty = 0, restored = 0;
	g_srvDoNumbers.clear();
	for (const dt::Bank bank : Banks) {
		const auto b = static_cast<uint32_t>(bank);
		int16_t firstOwn[ColumnCount];  // the loader numbers its functions above the slots D2R has
		std::fill(std::begin(firstOwn), std::end(firstOwn), INT16_MAX);
		for (const Bound& bound : g_bound) {
			const char* column = Tables[bound.table].table->name;
			int16_t* cell = CellAt(bank, bound.table, bound.row, column);
			const int16_t number = cell != nullptr ? *cell : int16_t {0};
			if (number <= 0 || number == bound.number) {
				plog::Error("sdkfunctions %s %d has no loader number in '%s', bank %u (cell %d)", column, bound.number, bound.row, b,
				            cell != nullptr ? number : -1);
				continue;
			}
			++numbered;
			firstOwn[bound.table] = std::min(firstOwn[bound.table], number);
			if (bound.table == srvdofunc && !Learn(number, bound.number)) {
				plog::Error("sdkfunctions srvdofunc: the loader's %d stands for %d and %d", number,
				            g_srvDoNumbers[static_cast<size_t>(number)], bound.number);
			}
			if (!bound.carrier) {
				continue;
			}
			for (const OverrideCell& o : Overrides) {
				if (o.table != bound.table || o.number != bound.number) {
					continue;
				}
				++cells;
				if (WriteCell(CellAt(bank, bound.table, o.key, o.cell), number)) {
					++written;
				} else {
					plog::Error("sdkfunctions %s '%s' not set to %d, bank %u", o.cell, o.key, number, b);
				}
			}
			if (!WriteCell(cell, 0)) {
				plog::Error("sdkfunctions %s of '%s' not emptied, bank %u", column, bound.row, b);
			}
			plog::Info("sdkfunctions %s %d is the loader's %d in bank %u", column, bound.number, number, b);
		}
		for (const OverrideCell& o : Overrides) {
			int16_t* cell = CellAt(bank, o.table, o.key, o.cell);
			if (cell == nullptr || *cell != 0) {
				continue;  // a number D2R or the loader has
			}
			++empty;
			if (o.number < firstOwn[o.table] && WriteCell(cell, static_cast<int16_t>(o.number))) {
				++restored;
			} else {
				plog::Error("sdkfunctions %s '%s' not set back to %d, bank %u", o.cell, o.key, o.number, b);
			}
		}
	}
	plog::Info("sdkfunctions table load: %d/%d bound cells numbered, %d/%d override cells written, %d/%d empty slots put back",
	           numbered, static_cast<int>(g_bound.size() * std::size(Banks)), written, cells, restored, empty);
}

auto ListenForTables(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                          .callback = OnTablesLoaded};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	return context->QueryService(&g_dataTables) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasDataTableServiceField(g_dataTables, D2RL::DataTableServiceWriteColumnFieldEnd) &&
	       context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) &&
	       lifecycle->registerDataTablesLoadedListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success;
}

// The loader took the table's address out of the code, so the fixed one is checked by content instead: the stock slots
// that plugin/common/loader140_cache.inc lists for it. That list leaves out every slot a plugin or the loader patches.
auto HoldsStockSlots(const TableInfo& info) noexcept -> bool {
	for (const sigscan::CacheRow& row : image_gate::Rows) {
		if (row.entry != info.entry || row.rva != info.rva || row.expectedBytes == nullptr) {
			continue;
		}
		uint8_t bytes[sigscan::MaxPattern];
		bool fixed[sigscan::MaxPattern];
		uint8_t actual[sigscan::MaxPattern];
		const int length = sigscan::Parse(row.expectedBytes, bytes, fixed);
		if (length <= 0 || ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(d2r::imageBase + row.rva), actual,
		                                     static_cast<SIZE_T>(length), nullptr) == 0) {
			return false;
		}
		for (int i = 0; i < length; ++i) {
			if (fixed[i] && actual[i] != bytes[i]) {
				return false;
			}
		}
		return true;
	}
	return false;
}

void PrepareTables(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	int relocated = 0;
	for (const TableInfo& info : Tables) {
		relocated += info.entry->state == sigscan::State::OutOfImage ? 1 : 0;
	}
	const D2RL::GameFunctionService* service = nullptr;
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success || service == nullptr) {
		std::snprintf(report, size, "FAILED: the loader has no GameFunction service, so every skill and missile function stays off");
		plog::Error("sdktables %s", report);
		return;
	}
	int refused = 0;
	for (int c = 0; c < ColumnCount; ++c) {
		const TableInfo& info = Tables[c];
		if (!HoldsStockSlots(info)) {
			++refused;
			plog::Error("sdktables: %s table mismatch at RVA 0x%llX: D2R's stock functions are not there, so its functions stay off",
			            info.table->name, static_cast<unsigned long long>(info.rva));
			continue;
		}
		g_ours[c].assign(static_cast<size_t>(info.table->slots), 0);
		info.entry->state = sigscan::State::Ok;
		info.entry->rva = info.rva;
		info.entry->address = d2r::imageBase + info.rva;
	}
	g_service = service;
	g_context = context;
	const bool listening = ListenForTables(context);
	if (!listening) {
		plog::Error("sdktables: no table listener; item novas, charge-up releases and elite revives do not work, and the game can "
		            "crash when an item casts Fire Ball or another skill with ItemEffect 187 or 188 (assert on ItemEffect 0)");
	}
	std::snprintf(report, size, "%d of %d tables moved by the loader, %d checked%s%s", relocated, static_cast<int>(ColumnCount),
	              static_cast<int>(ColumnCount) - refused, refused == 0 ? "" : " (FAILED: table mismatch)", listening ? "" : " (FAILED: no listener)");
}

auto NamedByOverride(int column, int number) noexcept -> bool {
	for (const OverrideCell& cell : Overrides) {
		if (cell.table == column && cell.number == number) {
			return true;
		}
	}
	return false;
}

int g_carried = 0;

auto Carries(Column column, const char* row) noexcept -> bool {
	for (const Bound& b : g_bound) {
		if (b.carrier && b.table == column && b.row == row) {
			return true;
		}
	}
	return false;
}

// Binds a function named by an override cell to the first carrier of its do column that is free and takes it.
void Carry(const D2RL::PluginContext* context, Column column, int number, gf::FunctionHandle handle) noexcept {
	const char* const name = Tables[column].table->name;
	for (const char* row : Carriers) {
		if (Carries(column, row)) {
			continue;
		}
		const gf::BindFunctionRequest request {.structSize = gf::BindFunctionRequestSize,
		                                       .function = handle,
		                                       .rowName = row,
		                                       .rowId = gf::NoRow,
		                                       .cell = gf::RowCell::Default};
		gf::RowBindingHandle binding = gf::InvalidRowBindingHandle;
		const gf::Result result = g_service->bindFunctionToRow(context, &request, &binding);
		if (result == gf::Result::Success) {
			g_bound.push_back({column, number, row, true});
			++g_carried;
			return;
		}
		plog::Warn("sdkfunctions %s %d: carrier '%s' refused (%u)", name, number, row, static_cast<uint32_t>(result));
	}
	plog::Error("sdkfunctions %s %d has no carrier", name, number);
}

void BindFunctions(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	if (g_service == nullptr) {
		std::snprintf(report, size, "FAILED: no GameFunction service");
		return;
	}
	g_closed = true;
	int changed = 0, registered = 0, rows = 0, bound = 0;
	for (int c = 0; c < ColumnCount; ++c) {
		const TableInfo& info = Tables[c];
		for (int slot = 1; slot < static_cast<int>(g_ours[c].size()); ++slot) {
			const uint64_t function = g_ours[c][static_cast<size_t>(slot)];
			if (function == 0) {
				continue;
			}
			++changed;
			gf::FunctionHandle handle = gf::InvalidFunctionHandle;
			const gf::Result result = Register(context, info, slot, function, &handle);
			if (result != gf::Result::Success) {
				plog::Error("sdkfunctions %s %d not registered (%u)", info.table->name, slot, static_cast<uint32_t>(result));
				continue;
			}
			++registered;
			if (NamedByOverride(c, slot)) {
				Carry(context, static_cast<Column>(c), slot, handle);
			}
			for (const Row& row : Rows) {
				if (row.column != c || row.number != slot) {
					continue;
				}
				++rows;
				const gf::BindFunctionRequest request {.structSize = gf::BindFunctionRequestSize,
				                                       .function = handle,
				                                       .rowName = row.key,
				                                       .rowId = gf::NoRow,
				                                       .cell = gf::RowCell::Default};
				gf::RowBindingHandle binding = gf::InvalidRowBindingHandle;
				const gf::Result bind = g_service->bindFunctionToRow(context, &request, &binding);
				if (bind == gf::Result::Success) {
					++bound;
					g_bound.push_back({static_cast<Column>(c), slot, row.key, false});
				} else {
					plog::Error("sdkfunctions %s %d not bound to '%s' (%u)", info.table->name, slot, row.key,
					            static_cast<uint32_t>(bind));
				}
			}
		}
	}
	std::snprintf(report, size, "%d/%d functions registered, %d/%d rows bound, %d carried", registered, changed, bound, rows,
	              g_carried);
}

parts::PartReg g_tables(15, "sdktables", parts::Reported<PrepareTables>);
parts::PartReg g_bind(1000, "sdkfunctions", parts::Reported<BindFunctions>);

}  // namespace

auto SlotFunction(const sigscan::Entry& table, int slot) noexcept -> uint64_t {
	const uint64_t* ours = Ours(table, slot);
	if (ours != nullptr && *ours != 0) {
		return *ours;
	}
	return table.state == sigscan::State::Ok ? *reinterpret_cast<const uint64_t*>(table.address + static_cast<uint64_t>(slot) * 8) : 0;
}

auto Replace(const sigscan::Entry& table, int slot, uint64_t expected, const void* function) noexcept -> bool {
	uint64_t* ours = Ours(table, slot);
	if (g_closed || slot == 0 || ours == nullptr || function == nullptr || SlotFunction(table, slot) != expected) {
		return false;
	}
	*ours = reinterpret_cast<uint64_t>(function);
	return true;
}

auto SkillsTxtNumber(int32_t number) noexcept -> int32_t {
	const bool ours = number > 0 && static_cast<size_t>(number) < g_srvDoNumbers.size() && g_srvDoNumbers[static_cast<size_t>(number)] != 0;
	return ours ? g_srvDoNumbers[static_cast<size_t>(number)] : number;
}

auto HostMissileHitCall() noexcept -> const gf::MissileCall* { return t_hostHit; }

void ClientMissileStep(d2r::Unit* missile, float partFrame) noexcept {
	const gf::MissileCall* call = t_clientStep;
	if (call == nullptr) {
		d2r::Engine<MissileCltDoFn>(d2r::sig::MissileCltDoDefault)(missile, partFrame);
		return;
	}
	constexpr uint32_t StockStep = 1;  // pCltDoFunc 1 is MissileCltDoDefault
	gf::CallResult result = 0;
	(void)g_service->callStockFunction(g_context, call->call, StockStep, &result);
}

}  // namespace sdk_functions
