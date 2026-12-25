// pd2rX (BRODIABLO/Diablo#1578): sdk_functions.cpp against doubles of the loader's services and an image that holds D2R's
// stock slots (loader140_cache.inc). The rows are the mod's own (function_rows.inc).
#include "../core-rules/sdk_functions/sdk_functions.cpp"
#include "entry_uses.h"  // core-rules' table: the include path has it first

#include <cstdio>
#include <string>

namespace {

namespace sf = sdk_functions;
namespace gfn = D2RL::GameFunctions;

constexpr size_t ImageSize = 0x2400000;
std::vector<std::string> g_registered, g_boundRows;
bool g_noService = false;
int g_errors = 0;

void Log(const D2RL::PluginContext*, const char*) noexcept {}
void Error(const D2RL::PluginContext*, const char*) noexcept { ++g_errors; }

auto __cdecl RegisterSkill(const D2RL::PluginContext*, const gfn::SkillFunctionRegistration* r, gfn::FunctionHandle* handle) noexcept -> gfn::Result {
	g_registered.emplace_back(r->name);
	*handle = g_registered.size();
	return gfn::Result::Success;
}
auto __cdecl RegisterMissile(const D2RL::PluginContext*, const gfn::MissileFunctionRegistration* r, gfn::FunctionHandle* handle) noexcept -> gfn::Result {
	g_registered.emplace_back(r->name);
	*handle = g_registered.size();
	return gfn::Result::Success;
}
auto __cdecl BindRow(const D2RL::PluginContext*, const gfn::BindFunctionRequest* r, gfn::RowBindingHandle* handle) noexcept -> gfn::Result {
	g_boundRows.emplace_back(g_registered[static_cast<size_t>(r->function) - 1] + " " + r->rowName);
	*handle = g_boundRows.size();
	return gfn::Result::Success;
}
const D2RL::GameFunctionService g_functionsService {.serviceSize = sizeof(D2RL::GameFunctionService), .serviceVersion = D2RL::GameFunctionService::AbiVersion,
                                                    .registerSkillFunction = RegisterSkill,
                                                    .registerMissileFunction = RegisterMissile,
                                                    .bindFunctionToRow = BindRow};
auto __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::GameFunctionService::Id && !g_noService ? &g_functionsService : nullptr;
	return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
}

auto Ours1(d2r::Game*, d2r::Unit*, int32_t, int32_t) noexcept -> int64_t { return 1; }
auto Ours2(d2r::Game*, d2r::Unit*, int32_t, int32_t) noexcept -> int64_t { return 2; }

auto Bound(const char* text) -> bool { return std::find(g_boundRows.begin(), g_boundRows.end(), text) != g_boundRows.end(); }

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Error, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	plog::Init(&context, "sdk functions check");
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	// The image as D2RLoader 1.4.2 leaves it: D2R's tables are there, their signatures point outside
	std::vector<uint8_t> image(ImageSize);
	d2r::imageBase = reinterpret_cast<uint64_t>(image.data());
	int tables = 0;
	for (const sf::TableInfo& info : sf::Tables) {
		info.entry->state = sigscan::State::OutOfImage;
		for (const sigscan::CacheRow& row : image_gate::Rows) {
			uint8_t bytes[sigscan::MaxPattern] {};
			bool fixed[sigscan::MaxPattern] {};
			if (row.entry != info.entry || row.expectedBytes == nullptr) {
				continue;
			}
			const int length = sigscan::Parse(row.expectedBytes, bytes, fixed);
			std::memcpy(image.data() + row.rva, bytes, static_cast<size_t>(length));
			++tables;
		}
	}
	check("the cache lists the stock slots of all eight tables", tables == sf::ColumnCount);
	const sigscan::Entry& doTable = d2r::sig::SrvDoTable;
	const auto at = [&](int slot) { return image.data() + d2r::rva::SrvDoTable + static_cast<uint64_t>(slot) * 8; };
	const auto put = [&](int slot, uint64_t value) { std::memcpy(at(slot), &value, 8); };
	const auto stock = [&](int slot) { uint64_t value = 0; std::memcpy(&value, at(slot), 8); return value; };
	constexpr int Wrapped = 13, Untouched = 2, Free = 189;  // Zeal's do, Bash's, Split Throw's
	const uint64_t stock13 = stock(Wrapped) != 0 ? stock(Wrapped) : 0x1313;
	put(Wrapped, stock13);
	const uint64_t stockUntouched = stock(Untouched);
	put(172, 0x9999);  // another plugin's

	char report[512] = "";
	// The entry gate (entry_uses.h) runs before each part (BRODIABLO/Diablo#1552)
	check("the gate lets the repair run while the tables are outside the image", pd2r::EntriesOk("part", "sdktables", report, sizeof(report)));
	bool refused = true;
	for (const sf::TableInfo& info : sf::Tables) {
		refused = refused && !pd2r::Require(report, sizeof(report), {info.entry});
	}
	check("gated on the tables it repairs, it would be off", refused);
	check("a rule that needs a table is off before the repair", !pd2r::EntriesOk("rule", "InstallTaunt", report, sizeof(report)));
	check("an unresolved table gives no function", sf::SlotFunction(doTable, Wrapped) == 0);
	check("before the tables are checked nothing is taken", !sf::Replace(doTable, Free, 0, reinterpret_cast<const void*>(&Ours1)));
	g_noService = true;
	sf::PrepareTables(&context, report, sizeof(report));
	check("no GameFunction service: the report says FAILED and nothing is taken",
	      std::strstr(report, "FAILED") != nullptr && !sf::Replace(doTable, Free, 0, reinterpret_cast<const void*>(&Ours1)));
	g_noService = false;
	for (const sf::TableInfo& info : sf::Tables) {
		info.entry->state = sigscan::State::OutOfImage;
	}
	std::fill_n(image.begin() + d2r::rva::MissileCltHitTable, 512, uint8_t {0xcc});  // not D2R's
	sf::PrepareTables(&context, report, sizeof(report));
	check("a table without D2R's stock slots stays off, the others work",
	      std::strstr(report, "8 of 8 tables moved by the loader, 7 checked (FAILED: table mismatch)") != nullptr &&
	          !sf::Replace(d2r::sig::MissileCltHitTable, 66, sf::SlotFunction(d2r::sig::MissileCltHitTable, 66), reinterpret_cast<const void*>(&Ours1)));
	check("the repair points an entry back at D2R's table", doTable.state == sigscan::State::Ok &&
	      doTable.address == reinterpret_cast<uint64_t>(at(0)) && doTable.rva == d2r::rva::SrvDoTable);
	const std::vector<uint8_t> before = image;

	SrvDoFn own = nullptr;
	check("a free slot is taken", sf::Replace(doTable, Free, 0, reinterpret_cast<const void*>(&Ours1)));
	check("a taken slot is refused", !sf::Replace(doTable, Free, 0, reinterpret_cast<const void*>(&Ours2)));
	check("a slot another plugin wrote is refused", !sf::Replace(doTable, 172, 0, reinterpret_cast<const void*>(&Ours1)));
	check("a wrap keeps D2R's function", sf::Wrap<SrvDoFn>(doTable, Wrapped, own, &Ours1) && reinterpret_cast<uint64_t>(own) == stock13);
	check("a second wrap keeps the first", sf::Wrap<SrvDoFn>(doTable, Wrapped, own, &Ours2) && own == &Ours1);
	check("an empty slot is not wrapped", !sf::Wrap<SrvDoFn>(doTable, 188, own, &Ours1));
	check("a stock slot stays D2R's own", stockUntouched != 0 && sf::SlotFunction(doTable, Untouched) == stockUntouched);
	check("a replaced slot gives the rule's function", sf::SlotFunction(doTable, Wrapped) == reinterpret_cast<uint64_t>(&Ours2));
	check("the missile damage table has no kind", !sf::Replace(d2r::sig::MissileSrvDmgTable, 19, 0, reinterpret_cast<const void*>(&Ours1)));
	check("a slot past the table is refused", !sf::Replace(doTable, d2r::rva::SrvDoSlots, 0, reinterpret_cast<const void*>(&Ours1)));

	const int errors = g_errors;
	sf::BindFunctions(&context, report, sizeof(report));
	check("each slot is registered once, by number", g_registered == std::vector<std::string> {"srvdofunc-13", "srvdofunc-189"});
	check("their rows are bound", Bound("srvdofunc-13 Zeal") && Bound("srvdofunc-189 Split Throw"));
	check("the report counts them without an error", std::strncmp(report, "2/2 functions registered, ", 26) == 0 && g_errors == errors);
	check("after the load nothing is taken", !sf::Replace(doTable, 188, 0, reinterpret_cast<const void*>(&Ours1)));
	check("no table is written", image == before);
	return fail == 0 ? 0 : 1;
}
