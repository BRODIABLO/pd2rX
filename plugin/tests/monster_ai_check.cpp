// pd2rX (BRODIABLO/Diablo#1595): monster_ai.cpp against doubles of the loader's services and a table of D2R's thinks. The
// mercenary's row (61) and the Shadow Warrior's (105) go through SwapThink, as merc_ai.cpp and summon_ai.cpp install them.
#include "../core-rules/sdk_functions/monster_ai.cpp"

#include <vector>

namespace {

namespace ma = monster_ai;
namespace gf = D2RL::GameFunctions;

constexpr uint64_t TableRva = 0x1000;
std::vector<uint8_t> g_image(0x4000);
gf::MonsterAiWrapper g_callback[ma::Rows] {};
void* g_userData[ma::Rows] {};
int g_previous = 0, g_stockRuns = 0, g_mercRuns = 0, g_shadowRuns = 0;
uint8_t* g_seenTick = nullptr;
ma::AiFn g_mercStock = nullptr, g_shadowStock = nullptr;

void Log(const D2RL::PluginContext*, const char*) noexcept {}

auto __cdecl PatchWrite(const D2RL::PluginContext*, uint64_t rva, const void* expected, uint32_t expectedSize, uint64_t value, uint32_t size) noexcept -> bool {
	if (std::memcmp(g_image.data() + rva, expected, expectedSize) != 0) {
		return false;
	}
	std::memcpy(g_image.data() + rva, &value, size);
	return true;
}
auto __cdecl Previous(const D2RL::PluginContext*, gf::InvocationToken, gf::CallResult*) noexcept -> gf::Result {
	++g_previous;
	return gf::Result::Success;
}
auto __cdecl WrapAi(const D2RL::PluginContext*, const gf::MonsterAiWrapRegistration* r, gf::MonsterAiWrapHandle* handle) noexcept -> gf::Result {
	g_callback[r->records[0]] = r->callback;
	g_userData[r->records[0]] = r->userData;
	*handle = r->records[0] + 1;
	return gf::Result::Success;
}
// A unit's handle is its address
auto __cdecl FromNative(const D2RL::PluginContext*, const D2RL::Native::Unit* unit, D2RL::UnitHandle* handle) noexcept -> D2RL::Units::Result {
	*handle = static_cast<D2RL::UnitHandle>(reinterpret_cast<uintptr_t>(unit));
	return D2RL::Units::Result::Success;
}
const D2RL::GameFunctionService g_functions {.serviceSize = sizeof(D2RL::GameFunctionService),
                                             .serviceVersion = D2RL::GameFunctionService::AbiVersion,
                                             .callPreviousFunction = Previous,
                                             .wrapMonsterAi = WrapAi};
const D2RL::UnitService g_unitService {.serviceSize = sizeof(D2RL::UnitService), .serviceVersion = D2RL::UnitService::AbiVersion, .handleFromNative = FromNative};
auto __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::GameFunctionService::Id ? static_cast<const void*>(&g_functions)
	           : id == D2RL::UnitService::Id       ? static_cast<const void*>(&g_unitService)
	                                               : nullptr;
	return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
}

void Stock(d2r::Game*, d2r::Unit*, uint8_t*) noexcept { ++g_stockRuns; }
void Merc(d2r::Game* game, d2r::Unit* unit, uint8_t* tick) noexcept {
	++g_mercRuns;
	g_seenTick = tick;
	g_mercStock(game, unit, tick);
}
void Shadow(d2r::Game*, d2r::Unit*, uint8_t* tick) noexcept {
	++g_shadowRuns;
	g_seenTick = tick;
}

}  // namespace

int main() {
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .patchWrite = PatchWrite, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	plog::Init(&context, "monster ai check");
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	d2r::imageBase = reinterpret_cast<uint64_t>(g_image.data());
	auto& table = d2r::sig::AiTable;
	table.rva = TableRva;
	table.address = d2r::imageBase + TableRva;
	const auto stock = reinterpret_cast<uint64_t>(&Stock);
	for (int row = 0; row < ma::Rows; ++row) {
		std::memcpy(g_image.data() + ma::SlotRva(row, ma::Think), &stock, sizeof(stock));
	}
	const std::vector<uint8_t> before = g_image;

	table.state = sigscan::State::Unresolved;
	check("without the AI table nothing is taken", !ma::SwapThink(&context, 61, &Merc, &g_mercStock) && g_image == before);
	table.state = sigscan::State::Ok;

	char report[256] = "";
	ma::CopyTable(&context, report, sizeof(report));
	check("a row past the table is refused", !ma::SwapThink(&context, ma::Rows, &Merc, &g_mercStock));
	check("the mercenary's think goes in and keeps D2R's", ma::SwapThink(&context, 61, &Merc, &g_mercStock) && g_mercStock == &Stock);
	check("the Shadow Warrior's think goes in", ma::SwapThink(&context, 105, &Shadow, &g_shadowStock));
	ma::WrapThinks(&context, report, sizeof(report));
	check("both rows are wrapped, no other", g_callback[61] != nullptr && g_callback[105] != nullptr && g_callback[106] == nullptr &&
	                                             std::strcmp(report, "2/2 thinks wrapped, 0 pointers not put back") == 0);
	check("the table holds D2R's pointers again", g_image == before);
	if (g_callback[61] == nullptr || g_callback[105] == nullptr) {
		return 1;
	}

	alignas(8) uint8_t merc[0x200] {}, shadow[0x200] {}, tick[0x40] {};
	const auto think = [&](uint32_t row, uint8_t* unit) {
		const gf::MonsterAiCall call {.structSize = sizeof(gf::MonsterAiCall), .monster = static_cast<D2RL::UnitHandle>(reinterpret_cast<uintptr_t>(unit))};
		g_callback[row](&context, row, &call, g_userData[row]);
	};
	const auto note = [&](uint8_t* unit) { ma::NoteTick(nullptr, reinterpret_cast<d2r::Unit*>(unit), tick); };

	note(merc);
	think(61, merc);
	check("a mercenary runs our think with its tick block, then D2R's", g_mercRuns == 1 && g_seenTick == tick && g_stockRuns == 1 && g_previous == 0);
	g_seenTick = nullptr;
	note(shadow);
	think(105, shadow);
	check("a Shadow Warrior runs our think with its tick block and not D2R's", g_shadowRuns == 1 && g_seenTick == tick && g_stockRuns == 1 && g_previous == 0);
	think(105, shadow);
	check("a used tick block does not serve twice: D2R's think runs", g_shadowRuns == 1 && g_previous == 1);
	note(merc);
	think(105, shadow);
	check("another unit's tick block is not used", g_shadowRuns == 1 && g_previous == 2);
	return fail == 0 ? 0 : 1;
}
