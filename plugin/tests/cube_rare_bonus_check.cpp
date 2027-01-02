// A Cube press that makes a shard rare (BRODIABLO/Diablo#2086), run through core-rules' own install, table load and executor hook on fake
// items: the press must find the corruption rows, and a rare that got only the mark must not count as a bonus.
#include "../core-rules/cube_rules.cpp"

#include <string>
#include <vector>

auto RemotePlayerNamed(uint32_t) noexcept -> bool { return false; }
auto RemotePlayerHandle(const D2RL::PluginContext*, uint32_t, D2RL::PlayerHandle*) noexcept -> bool { return false; }
auto MarkSocketedCompact(Unit*) noexcept -> bool { return false; }
auto KeepCubeLeftovers(Game*, Unit*, const uint8_t*) noexcept -> bool { return true; }
auto MakeCubeLeftovers() noexcept -> void {}
auto CubeJobLookups() noexcept -> bool { return false; }
auto CubeLocalPlayerId() noexcept -> uint32_t { return 0; }
auto CubePresser(uint32_t, uint32_t, Game*&) noexcept -> Unit* { return nullptr; }

namespace {
using namespace d2r::rva;
namespace dt = D2RL::DataTables;
namespace life = D2RL::Lifecycle;
constexpr int32_t Corrupt = 5, CorruptNum = 7, Bonus = 9;  // property numbers
constexpr int RollRow = 0, RareRow = 1, BonusRow = 2, Rows = 3;

struct Fake {
	alignas(16) std::array<uint8_t, 0x200> unit {};
	uint32_t code = 0;
	int32_t quality = 2;
	auto Get() -> Unit* { return reinterpret_cast<Unit*>(unit.data()); }
};
std::array<Fake, 2> cube;  // the gear and the shard
alignas(16) std::array<uint8_t, 0x400> game {}, player {};
alignas(16) uint8_t rows[Rows * CubeRecordSize] {};
uint32_t tableRows = Rows;  // what getTable tells; getRow always has the rows
std::vector<life::DataTablesLoadedListener> listeners;
std::vector<int32_t> applied;  // the property numbers put on the new rare
int sent = 0, failures = 0;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}
template <class T> void Put(int row, int at, T value) { std::memcpy(rows + row * CubeRecordSize + at, &value, sizeof value); }
void Mod(int row, int index, int32_t property, int16_t min, int16_t max) {
	const int at = CubeOutMods + index * CubeModSize;
	Put(row, at, property), Put(row, at + 6, min), Put(row, at + 8, max);
}
void MakeRows() {
	for (int row = 0; row < Rows; ++row) {
		Put(row, CubeEnabled, uint8_t {1});
		Put(row, CubeOp, uint8_t {16});
		Put(row, CubeParam, int32_t {pd2rx::rarebonus::StatCorruptor});
		for (int m = 0; m < OutputMods; ++m) Mod(row, m, -1, 0, 0);
	}
	Mod(RollRow, 0, CorruptNum, 1, 1000);
	Put(RareRow, CubeValue, int32_t {250});
	Put(RareRow, CubeOutType, uint8_t {0xff});
	Put(RareRow, CubeOutQuality, uint8_t {6});
	Mod(RareRow, 0, Corrupt, 100, 100);
	Mod(RareRow, 1, CorruptNum, 3001, 3001);
	Put(BonusRow, CubeValue, int32_t {1000});
	Put(BonusRow, CubeInputs + 6, uint8_t {6});  // takes a rare
	Mod(BonusRow, 0, Bonus, 3, 3);
	Mod(BonusRow, 1, CorruptNum, 1001, 1001);
}

auto FakeOf(Unit* unit) -> Fake& { return unit == cube[0].Get() ? cube[0] : cube[1]; }
auto Inventory(Unit*, const char*, int32_t) noexcept -> void* { return player.data(); }
auto First(void*) noexcept -> Unit* { return cube[0].Get(); }
auto Next(Unit* unit) noexcept -> Unit* { return unit == cube[0].Get() ? cube[1].Get() : nullptr; }
auto Page(Unit*) noexcept -> uint8_t { return CubePageCube; }
auto Code(Unit* unit) noexcept -> uint32_t { return FakeOf(unit).code; }
auto Quality(Unit* unit) noexcept -> int32_t { return FakeOf(unit).quality; }
auto Stat(Unit*, int32_t, int32_t) noexcept -> int32_t { return 0; }
auto Zero(Unit*) noexcept -> uint32_t { return 0; }
auto Banks(uint32_t) noexcept -> void* { return nullptr; }
void Search(SearchResult* result, Game*, Unit*, MatchOut*) noexcept { *result = {.row = RareRow, .found = 1}; }
void Apply(Unit* unit, int32_t* property) noexcept {
	if (unit == cube[0].Get()) applied.push_back(property[0]);
}
void SendOne(Game*, Unit*, Unit*, uint32_t, uint32_t, int32_t, uint8_t, uint8_t, uint32_t) noexcept { ++sent; }
// D2R's executor: a row that makes a rare replaces the gear and puts the row's own mods on it
auto Execute(Game*, Unit*, const uint8_t* row, MatchOut*) noexcept -> uint64_t {
	if (row[CubeOutQuality] == 6) {
		cube[0].quality = 6;
		*reinterpret_cast<uint32_t*>(cube[0].unit.data() + UnitIdField) += 10;
		pd2rx::rarebonus::PutMods(cube[0].Get(), row);
	}
	return 1;
}

auto __cdecl GetTable(const D2RL::PluginContext*, dt::Bank, dt::TableId, dt::TableView* view) noexcept -> dt::Result {
	view->rows = rows;
	view->rowCount = tableRows;
	view->rowSize = CubeRecordSize;
	return dt::Result::Success;
}
auto __cdecl GetRow(const D2RL::PluginContext*, dt::Bank, dt::TableId, uint32_t index, dt::RowView* view) noexcept -> dt::Result {
	view->row = rows + index * CubeRecordSize;
	view->rowSize = CubeRecordSize;
	return dt::Result::Success;
}
auto __cdecl Listen(const D2RL::PluginContext*, const life::DataTablesLoadedListener* listener, life::ListenerHandle* handle) noexcept
	-> life::Result {
	listeners.push_back(*listener);
	*handle = listeners.size();
	return life::Result::Success;
}
auto __cdecl FindService(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	static const D2RL::DataTableService tables {.serviceSize = sizeof(D2RL::DataTableService),
	                                            .serviceVersion = D2RL::DataTableService::AbiVersion,
	                                            .getTable = GetTable,
	                                            .getRow = GetRow};
	static const D2RL::LifecycleService lifecycle {.serviceSize = sizeof(D2RL::LifecycleService),
	                                               .serviceVersion = D2RL::LifecycleService::AbiVersion,
	                                               .registerDataTablesLoadedListener = Listen};
	*service = id == D2RL::DataTableService::Id ? static_cast<const void*>(&tables)
	           : id == D2RL::LifecycleService::Id ? static_cast<const void*>(&lifecycle)
	                                              : nullptr;  // the reroll's and the upgrades' services: those stay off
	return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
}

template <class Fn> void Set(sigscan::Entry& entry, Fn fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}
void LoadTables(const D2RL::PluginContext* context) {
	const life::DataTablesLoadedEvent event {};
	for (const auto& listener : listeners) listener.callback(context, &event, listener.userData);
}
// A Worldstone Shard with white gear; the roll row runs and the search then finds the "destroyed (rare)" row
void Press() {
	cube[0].quality = 2;
	cube[1].code = CodeShard;
	*reinterpret_cast<uint32_t*>(cube[0].unit.data() + UnitIdField) = 1;
	*reinterpret_cast<uint32_t*>(cube[1].unit.data() + UnitIdField) = 2;
	applied.clear();
	sent = 0;
	MatchOut out {};
	CubeExecute(reinterpret_cast<Game*>(game.data()), reinterpret_cast<Unit*>(player.data()), rows + RollRow * CubeRecordSize, &out);
}
auto Counts(const char* text) -> bool {
	char line[400];
	CubeRuleCounters(line, sizeof line);
	return std::string(line).find(text) != std::string::npos;
}
}  // namespace

int main() {
	Set(d2r::sig::UnitInventory, &Inventory);
	Set(d2r::sig::InventoryFirstItem, &First);
	Set(d2r::sig::InventoryNextItem, &Next);
	Set(d2r::sig::ItemPage, &Page);
	Set(d2r::sig::ItemStorePage, &Page);
	Set(d2r::sig::ItemCode, &Code);
	Set(d2r::sig::ItemQuality, &Quality);
	Set(d2r::sig::UnitStat, &Stat);
	Set(d2r::sig::UnitPackedXY, &Zero);
	Set(d2r::sig::DataTables, &Banks);
	Set(d2r::sig::CubeRecipeSearch, &Search);
	Set(d2r::sig::ApplyCubeMod, &Apply);
	Set(d2r::sig::SendItem, &SendOne);
	propids::g_ids["corruptnum"] = CorruptNum;
	game[GameDataFlag] = 3;
	MakeRows();

	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .queryService = FindService};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	char report[400];
	InstallCubeRules(&context, report, sizeof report);
	g_executorOriginal = &Execute;  // the fake loader installs no hook

	Press();
	Check(applied == std::vector<int32_t> {Corrupt, CorruptNum} && Counts("rare bonuses 0, mark only 1") && Counts("recipe rows 0"),
	      "before a table load the rare gets the mark alone, and the counters say so");

	LoadTables(&context);
	Press();
	Check(applied == std::vector<int32_t> {Bonus, CorruptNum}, "a Cube rare gets the bonus row's mods and not the mark");
	Check(sent == 1, "the rare is sent again with its bonus");
	Check(Counts("rare bonuses 1, mark only 1") && Counts("recipe rows 3"), "a real bonus counts as one");

	tableRows = 0;
	LoadTables(&context);
	Press();
	Check(applied == std::vector<int32_t> {Corrupt, CorruptNum} && Counts("rare bonuses 1, mark only 2") && Counts("recipe rows 0"),
	      "an empty table gives the mark alone and counts no bonus");
	return failures == 0 ? 0 : 1;
}
