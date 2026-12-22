// Skeleton Key on D2RLoader 1.4.2 (BRODIABLO/Diablo#1413): a site hook before each key use call answers 1 and resumes after
// the call when the player holds an `rkey`, and leaves the call alone otherwise; each lock turns off alone with a reason.
#include "../core-rules/skill/skeleton_key.cpp"

#include <Windows.h>

#include <string>
#include <vector>

namespace {

// The two calls as the 1.4.2 image has them, one byte before each match, in this executable's code
#pragma section(".text")
__declspec(allocate(".text")) extern const uint8_t ChestCode[] = {
	0xcc, 0x83, 0xf8, 0x06, 0x74, 0x2e, 0x48, 0x8b, 0x4d, 0x10, 0x48, 0x8b, 0x51, 0x10, 0x48, 0x8b, 0x09, 0xe8, 0x61,
	0xef, 0x89, 0x03, 0x85, 0xc0, 0x75, 0x1a, 0x48, 0x8b, 0x45, 0x10, 0xba, 0x17, 0x00, 0x00, 0x00};
__declspec(allocate(".text")) extern const uint8_t DoorCode[] = {
	0xcc, 0x83, 0xf8, 0x06, 0x0f, 0x85, 0x47, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x56, 0x10, 0x48, 0x8b, 0x0e, 0xe8, 0xf2, 0xf1,
	0x89, 0x03, 0x85, 0xc0, 0x0f, 0x85, 0x09, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x4e, 0x10, 0x8d, 0x50, 0x17};
constexpr size_t SiteAt = 10;

int g_failures = 0;
std::string g_log;
std::vector<mut::SiteHookRequest> g_hooks;
uint64_t g_refuse = 0;  // the site whose commit fails
int g_cancelled = 0;
D2RL::MutationService g_mutations {};

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

auto Logged(const char* text) -> int {
	int count = 0;
	for (size_t at = g_log.find(text); at != std::string::npos; at = g_log.find(text, at + 1)) {
		++count;
	}
	return count;
}

auto Query(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = &g_mutations;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {
	.contextSize = D2RL::PluginContextSize, .api = &Api, .exeBase = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr))};

// An inventory of items with a page and a code; an item is its own address
struct Item {
	uint8_t page;
	uint32_t code;
};
std::vector<Item> g_items;

auto Inventory_(Unit*, const char*, int32_t) noexcept -> void* { return &g_items; }
auto ItemAt(size_t i) -> Unit* { return i < g_items.size() ? reinterpret_cast<Unit*>(&g_items[i]) : nullptr; }
auto First(void*) noexcept -> Unit* { return ItemAt(0); }
auto Next(Unit* item) noexcept -> Unit* { return ItemAt(static_cast<size_t>(reinterpret_cast<Item*>(item) - g_items.data()) + 1); }
auto Page(Unit* item) noexcept -> uint8_t { return reinterpret_cast<Item*>(item)->page; }
auto Code(Unit* item) noexcept -> uint32_t { return reinterpret_cast<Item*>(item)->code; }

template <typename Fn>
void Resolve(sigscan::Entry& entry, Fn* fn) {
	entry.state = sigscan::State::Ok;
	entry.address = reinterpret_cast<uint64_t>(fn);
}

auto Rva(const uint8_t* code) -> uint64_t { return reinterpret_cast<uint64_t>(code) - Context.exeBase; }

auto Install() -> std::string {
	g_hooks.clear();
	g_log.clear();
	char report[160] = "rules";
	const bool on = InstallSkeletonKey(&Context, report, sizeof(report));
	return std::string(report) + (on ? "|1" : "|0");
}

void Installs() {
	g_mutations.serviceVersion = D2RL::MutationService::AbiVersion;
	g_mutations.serviceSize = D2RL::MutationServiceSize;
	g_mutations.beginTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle*) noexcept { return mut::Result::Success; };
	g_mutations.stageSiteHook = [](const D2RL::PluginContext*, mut::TransactionHandle, const mut::SiteHookRequest* request,
	                               mut::OperationHandle*) noexcept {
		g_hooks.push_back(*request);
		return mut::Result::Success;
	};
	g_mutations.commit = [](const D2RL::PluginContext*, mut::TransactionHandle, mut::CommitResult*) noexcept {
		return g_hooks.back().rva == g_refuse ? mut::Result::Unsupported : mut::Result::Success;
	};
	g_mutations.cancelTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle) noexcept {
		++g_cancelled;
		return mut::Result::Success;
	};
	Check(Install() == "rules; skeleton-key: pd2 unlimited FAILED|0" && g_hooks.empty() && Logged("inventory function was not found") == 1,
	      "an unresolved inventory function turns the rule off");
	Resolve(d2r::sig::UnitInventory, &Inventory_);
	Resolve(d2r::sig::InventoryFirstItem, &First);
	Resolve(d2r::sig::InventoryNextItem, &Next);
	Resolve(d2r::sig::ItemPage, &Page);
	Resolve(d2r::sig::ItemCode, &Code);

	g_mutations.serviceSize = D2RL::MutationServiceStageFunctionWrapFieldEnd;
	Check(Install() == "rules; skeleton-key: pd2 unlimited FAILED|0" && Logged("no site hook service") == 1,
	      "a loader without site hooks is named");
	g_mutations.serviceSize = D2RL::MutationServiceSize;

	g_refuse = Rva(DoorCode) + SiteAt;
	Check(Install() == "rules; skeleton-key: pd2 unlimited chests on, doors FAILED|0" && g_cancelled == 1, "a refused door leaves chests on");
	g_refuse = Rva(ChestCode) + SiteAt;
	Check(Install() == "rules; skeleton-key: pd2 unlimited chests FAILED, doors on|0" && g_cancelled == 2, "a refused chest leaves doors on");
	g_refuse = 0;
	Check(Install() == "rules; skeleton-key: pd2 unlimited on|1" && g_hooks.size() == 2, "both sites hook");
	const uint8_t* code[] = {ChestCode, DoorCode};
	for (size_t i = 0; i < g_hooks.size(); ++i) {
		const mut::SiteHookRequest& hook = g_hooks[i];
		const uint8_t* site = code[i] + SiteAt;
		Check(hook.structSize == mut::SiteHookRequestSize && hook.rva == Rva(site) && hook.expectedSize == SiteSize &&
		          std::memcmp(hook.expectedBytes, site, SiteSize) == 0 && site[SiteSize] == 0xe8 && site[AfterCall] == 0x85,
		      "the site ends at the key use call and resumes at its result test");
	}
}

auto Run(int lock, int32_t unitType) -> mut::SiteContext {
	alignas(8) uint8_t player[0x200] = {};
	std::memcpy(player + d2r::rva::UnitType, &unitType, sizeof(unitType));
	uint64_t args[4] = {1, 2, reinterpret_cast<uint64_t>(player), 0};
	mut::SiteContext site {.structSize = mut::SiteContextSize, .rva = g_hooks[lock].rva, .rax = 0x55};
	(lock == 0 ? site.rcx : site.rsi) = reinterpret_cast<uint64_t>(args);
	g_hooks[lock].callback(&site, g_hooks[lock].userData);
	return site;
}

auto Opens(int lock, int32_t unitType = 0) -> bool {
	const mut::SiteContext site = Run(lock, unitType);
	return site.rax == 1 && site.resumeRva == g_hooks[lock].rva + AfterCall;
}

auto Untouched(int lock, int32_t unitType = 0) -> bool {
	const mut::SiteContext site = Run(lock, unitType);
	return site.rax == 0x55 && site.resumeRva == 0;
}

void Decides() {
	const uint32_t key = D2RL::Items::MakeItemCode("key"), rkey = D2RL::Items::MakeItemCode("rkey");
	g_items = {{0, key}, {4, rkey}, {255, rkey}};
	Check(Untouched(0) && Untouched(1), "ordinary keys, or a Skeleton Key in the stash or worn, leave the game's key use alone");
	Check(Logged("locked chest without a Skeleton Key") == 1 && Logged("locked door without a Skeleton Key") == 1, "each is logged");
	g_items = {{0, key}, {0, rkey}};
	Check(Opens(0) && Opens(1), "a Skeleton Key in the inventory opens both locks and skips the key use");
	Check(Opens(0) && Logged("locked chest opened with the Skeleton Key in the inventory, no key used") == 1, "logged once a session");
	g_items = {{0, key}, {3, rkey}};
	Check(Opens(0) && Logged("locked chest opened with the Skeleton Key in the cube, no key used") == 1, "the cube counts too");
	Check(Untouched(0, 1), "a monster does not use the player's rule");
	g_items.clear();
	Check(Untouched(0), "an empty inventory leaves the lock to the game");
}

}  // namespace

int main() {
	plog::Init(&Context, "check");
	Installs();
	Decides();
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
