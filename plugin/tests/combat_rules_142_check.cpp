// PD2's chance to hit, on the roll and on the character sheet, and the defense of a running player on D2RLoader 1.4.2
// (BRODIABLO/Diablo#1435): the site hooks are found in the 1.4.2 bytes, the roll and the sheet use one chance for the same
// numbers, a HitRollEvent listener's own chance stays, and a refused site turns its rule off with a reason.
#include "../core-rules/skill/running_defense.cpp"
#include "../core-rules/skill/sheet_to_hit.cpp"
#include "../core-rules/skill/to_hit.cpp"

#define NOMINMAX
#include <Windows.h>

#include <string>
#include <vector>

namespace {

namespace mut = D2RL::Mutations;

// The code around each site as the 1.4.2 image has it, in this executable's code
#pragma section(".text")
__declspec(allocate(".text")) extern const uint8_t RollCode[] = {
	0x8d, 0x0c, 0x18, 0x85, 0xc9, 0x74, 0x08, 0x6b, 0xc0, 0x64, 0x99, 0xf7, 0xf9, 0x8b, 0xd0, 0x8b, 0x4c, 0x24, 0x38,
	0x90, 0x90, 0x90, 0x90, 0x90, 0x41, 0x03, 0xcd, 0x41, 0x0f, 0xaf, 0xd5, 0x8d, 0x04, 0x12, 0x99, 0xf7, 0xf9,
	0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
	0xff, 0x15, 0x65, 0xf5, 0x9d, 0x03, 0x90, 0x90, 0x8b, 0x08, 0x48, 0x69, 0xd9, 0xc5, 0x90, 0xc6, 0x6a};
__declspec(allocate(".text")) extern const uint8_t RunCode[] = {
	0x48, 0x8b, 0xcf, 0xe8, 0x81, 0xf3, 0xef, 0xff, 0xff, 0x15, 0xdb, 0xfa, 0x9d, 0x03, 0x90, 0x90,
	0x48, 0x8b, 0xce, 0xe8, 0xa1, 0xf2, 0xef, 0xff};
__declspec(allocate(".text")) extern const uint8_t SheetDefenseCode[] = {
	0x48, 0x8b, 0xce, 0xe8, 0x01, 0x02, 0x03, 0x04, 0x83, 0xf8, 0x03, 0x75, 0x78, 0x48, 0x8d, 0x05};
__declspec(allocate(".text")) extern const uint8_t InputsCode[] = {
	0x49, 0x8b, 0xcc, 0xe8, 0x2e, 0x71, 0xe3, 0xfe, 0x85, 0xc0, 0x0f, 0x85, 0x94, 0x00, 0x00, 0x00,
	0x41, 0xb8, 0xa1, 0x00, 0x00, 0x00};
__declspec(allocate(".text")) extern const uint8_t ShownCode[] = {
	0x33, 0xd2, 0x48, 0x8d, 0x4c, 0x24, 0x40, 0x41, 0xb8, 0x00, 0x01, 0x00, 0x00, 0xe8, 0x44, 0xbc, 0xde, 0xff,
	0x0f, 0xb7, 0x4b, 0x36, 0xe8, 0xd3, 0x53, 0x94, 0x02, 0x48, 0x8b, 0xc8, 0xe8, 0x13, 0x9c, 0xcf, 0xfe, 0x48, 0x8b, 0xd8,
	0x48, 0xc7, 0x44, 0x24, 0x30, 0x0c, 0x00, 0x00, 0x00, 0x48, 0x8d, 0x05, 0xd0, 0x54, 0xaf, 0x00,
	0x48, 0x8d, 0x4c, 0x24, 0x28, 0x48, 0x89, 0x44, 0x24, 0x28, 0xe8, 0xaf, 0x53, 0x94, 0x02, 0x44, 0x8b, 0xce};

int g_failures = 0;
std::string g_log;
std::vector<mut::SiteHookRequest> g_staged, g_hooks;
uint64_t g_refuse = 0;  // a commit that holds this site fails
int g_cancelled = 0;
int32_t g_low = 5, g_high = 95;
D2RL::MutationService g_mutations {};
D2RL::GameRuleService g_gameRules {};

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

auto Logged(const char* text) -> bool { return g_log.find(text) != std::string::npos; }

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::GameRuleService::Id ? static_cast<const void*>(&g_gameRules) : &g_mutations;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {
	.contextSize = D2RL::PluginContextSize, .api = &Api, .exeBase = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr))};

auto Rva(const uint8_t* code) -> uint64_t { return reinterpret_cast<uint64_t>(code) - Context.exeBase; }

void Services() {
	g_mutations.serviceVersion = D2RL::MutationService::AbiVersion;
	g_mutations.serviceSize = D2RL::MutationServiceSize;
	g_mutations.beginTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle*) noexcept {
		g_staged.clear();
		return mut::Result::Success;
	};
	g_mutations.stageSiteHook = [](const D2RL::PluginContext*, mut::TransactionHandle, const mut::SiteHookRequest* request,
	                               mut::OperationHandle*) noexcept {
		g_staged.push_back(*request);
		return mut::Result::Success;
	};
	g_mutations.commit = [](const D2RL::PluginContext*, mut::TransactionHandle, mut::CommitResult*) noexcept {
		for (const mut::SiteHookRequest& hook : g_staged) {
			if (hook.rva == g_refuse) {
				return mut::Result::Unsupported;
			}
		}
		g_hooks.insert(g_hooks.end(), g_staged.begin(), g_staged.end());
		return mut::Result::Success;
	};
	g_mutations.cancelTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle) noexcept {
		++g_cancelled;
		return mut::Result::Success;
	};
	g_gameRules.serviceVersion = D2RL::GameRuleService::AbiVersion;
	g_gameRules.serviceSize = D2RL::GameRuleServiceSize;
	g_gameRules.getGameRule = [](const D2RL::PluginContext*, D2RL::GameRules::Rule rule, int32_t* value) noexcept {
		*value = rule == D2RL::GameRules::Rule::HitChanceMinPercent ? g_low : g_high;
		return D2RL::GameRules::Result::Success;
	};
}

using InstallFn = bool (*)(const D2RL::PluginContext*, char*, size_t) noexcept;
auto Install(InstallFn install) -> std::string {
	g_hooks.clear();
	g_log.clear();
	char report[200] = "rules";
	const bool on = install(&Context, report, sizeof(report));
	return std::string(report) + (on ? "|1" : "|0");
}

auto At_(size_t i, const uint8_t* site, uint32_t size) -> bool {
	return i < g_hooks.size() && g_hooks[i].rva == Rva(site) && g_hooks[i].expectedSize == size &&
	       std::memcmp(g_hooks[i].expectedBytes, site, size) == 0;
}

struct Numbers {
	int32_t ar, def, alvl, dlvl;
};

// The roll's two sites around the loader's own code: `listener` is a HitRollEvent listener's chance, -1 for none
auto RollWith(const Numbers& n, int32_t listener = -1) -> int32_t {
	alignas(16) uint8_t stack[0x80] = {};
	alignas(16) uint8_t units[2][0x200] = {};
	std::memcpy(stack + 0x38, &n.dlvl, 4);
	mut::SiteContext site {.structSize = mut::SiteContextSize, .rva = g_hooks[0].rva};
	site.rsp = reinterpret_cast<uint64_t>(stack);
	site.rsi = reinterpret_cast<uint64_t>(units[0]);
	site.r14 = reinterpret_cast<uint64_t>(units[1]);
	site.rax = static_cast<uint32_t>(n.ar);
	site.rbx = static_cast<uint32_t>(n.def);
	site.r13 = static_cast<uint32_t>(n.alvl);
	g_hooks[0].callback(&site, nullptr);
	if (site.resumeRva != Rva(RollCode) + 0x34 || RollCode[0x34] != 0xff) {
		return -1;
	}
	const auto raw = static_cast<int32_t>(site.rax);
	site.rdi = static_cast<uint32_t>(listener >= 0 ? listener : std::min(std::max(raw, g_low), g_high));
	site.rva = g_hooks[1].rva;
	site.resumeRva = 0;
	g_hooks[1].callback(&site, nullptr);
	return site.resumeRva == 0 ? static_cast<int32_t>(site.rdi) : -1;
}

// A roll that begins at a stack address: the first site, then `End` for the second. A nested roll's address is lower.
void Begin(uint8_t* rsp, int32_t ar, int32_t def) {
	mut::SiteContext site {.structSize = mut::SiteContextSize, .rva = g_hooks[0].rva};
	site.rsp = reinterpret_cast<uint64_t>(rsp);
	site.rax = static_cast<uint32_t>(ar);
	site.rbx = static_cast<uint32_t>(def);
	site.r13 = 85;
	g_hooks[0].callback(&site, nullptr);
}
auto End(uint8_t* rsp, int32_t loader) -> int32_t {
	mut::SiteContext site {.structSize = mut::SiteContextSize, .rva = g_hooks[1].rva};
	site.rsp = reinterpret_cast<uint64_t>(rsp);
	site.rdi = static_cast<uint32_t>(loader);
	g_hooks[1].callback(&site, nullptr);
	return static_cast<int32_t>(site.rdi);
}

void NestedRolls() {
	(void)Install(InstallToHit);
	alignas(16) static uint8_t stack[0x1000] = {};
	const int32_t level = 85;
	for (size_t at = 0x38; at + 4 <= sizeof(stack); at += 0x80) {
		std::memcpy(stack + at, &level, 4);  // the defender's level of the roll at at - 0x38
	}
	const auto frame = [](size_t depth) { return stack + 0xf00 - depth * 0x80; };
	Begin(frame(0), 10000, 100);
	Begin(frame(1), 1000, 1000);
	Check(End(frame(1), 55) == 55 && End(frame(0), 95) == 100, "a roll inside another's event leaves the outer one its chance");
	Begin(frame(0), 10000, 100);
	Begin(frame(1), 1000, 1000);
	Check(End(frame(0), 95) == 100 && End(frame(1), 95) == 95, "an inner roll that never ended does not hold the outer one back");
	Begin(frame(2), 1000, 1000);
	Begin(frame(1), 10000, 100);
	Check(End(frame(1), 95) == 100 && End(frame(2), 95) == 95, "an abandoned roll is dropped by the next one above it");
	Begin(frame(1), 1000, 1000);
	Begin(frame(1), 10000, 100);
	Check(End(frame(1), 95) == 100 && End(frame(1), 95) == 95, "a new roll in the same frame replaces an abandoned one, and ends once");
	for (size_t i = 0; i < 9; ++i) {
		Begin(frame(i), 10000, 100);
	}
	bool kept = End(frame(8), 95) == 95;
	for (size_t i = 8; i-- > 0;) {
		kept = kept && End(frame(i), 95) == 100;
	}
	Check(kept, "a ninth nested roll keeps the loader's limits, the eight around it do not");
}

int32_t g_stats[512] = {};
auto Stat_(d2r::Unit*, int32_t stat, int32_t) noexcept -> int32_t { return g_stats[stat]; }

auto SheetShows(const Numbers& n, uint32_t rowFlags = 0) -> int32_t {
	alignas(16) uint8_t frame[0x80] = {}, row[0x80] = {}, player[0x200] = {};
	std::memcpy(row + 0x3c, &rowFlags, 4);
	g_stats[12] = n.alvl;
	mut::SiteContext site {.structSize = mut::SiteContextSize, .rva = g_hooks[0].rva};
	site.rbp = reinterpret_cast<uint64_t>(frame + 0x40);
	site.rsi = reinterpret_cast<uint64_t>(row);
	site.r12 = reinterpret_cast<uint64_t>(player);
	site.r14 = static_cast<uint32_t>(n.ar);
	site.rbx = static_cast<uint32_t>(n.def);
	site.rdi = static_cast<uint32_t>(n.dlvl);
	g_hooks[0].callback(&site, nullptr);
	site.rsi = 42;  // the game's own chance
	g_hooks[1].callback(&site, nullptr);
	return static_cast<int32_t>(site.rsi);
}

void ToHit() {
	Check(Install(InstallToHit) == "rules; to-hit|1" && g_hooks.size() == 2 && At_(0, RollCode, 5) && At_(1, RollCode + 0x3c, 9),
	      "the roll's two sites hook");
	Check(RollWith({1000, 1000, 50, 50}) == 55 && RollWith({10, 1000, 10, 80}) == 5, "the roll uses PD2's chance");
	Check(RollWith({10000, 100, 85, 85}) == 100, "the loader's 95 limit does not hold PD2's 100 back");
	g_low = 20;
	g_high = 40;
	Check(RollWith({1000, 1000, 50, 50}) == 55 && RollWith({10, 1000, 10, 80}) == 5, "nor do other loader limits");
	g_low = 5;
	g_high = 95;
	Check(RollWith({10000, 100, 85, 85}, 30) == 30, "a listener's own chance stays");
	Check(!Logged("to-hit trace"), "no trace line at start");
	g_toHitTrace = true;
	(void)RollWith({1000, 1000, 50, 50});
	Check(Logged("AR 1000, defense 1000, levels 50 on 50: pd2 55, loader 55, rolled with 55"), "the trace names the inputs");
	g_toHitTrace = false;
	g_refuse = Rva(RollCode) + 0x3c;
	g_cancelled = 0;
	Check(Install(InstallToHit) == "rules; to-hit FAILED|0" && g_hooks.empty() && g_cancelled == 1 && Logged("commit result"),
	      "a refused site turns the whole rule off, with the reason");
	g_refuse = 0;
	g_mutations.serviceSize = D2RL::MutationServiceStageFunctionWrapFieldEnd;
	Check(Install(InstallToHit) == "rules; to-hit FAILED|0" && Logged("no site hook service"), "a loader without site hooks is named");
	g_mutations.serviceSize = D2RL::MutationServiceSize;
}

void Sheet() {
	const Numbers cases[] = {{1000, 1000, 50, 50}, {3000, 1000, 50, 50}, {5000, 500, 90, 99}, {10000, 100, 85, 85}, {10, 1000, 10, 80}};
	(void)Install(InstallToHit);
	int32_t rolled[std::size(cases)];
	for (size_t i = 0; i < std::size(cases); ++i) {
		rolled[i] = RollWith(cases[i]);
	}
	Check(Install(InstallSheetToHit) == "rules; sheet-to-hit: pd2 chance FAILED|0" && Logged("no unit stat function"),
	      "without the stat function the sheet stays D2R's");
	d2r::api.unitStat = &Stat_;
	Check(Install(InstallSheetToHit) == "rules; sheet-to-hit: pd2 chance on|1" && g_hooks.size() == 2 && At_(0, InputsCode, 8) &&
	          At_(1, ShownCode + 2, 11),
	      "the sheet's two sites hook");
	bool same = true;
	for (size_t i = 0; i < std::size(cases); ++i) {
		same = same && SheetShows(cases[i]) == rolled[i];
	}
	Check(same, "the sheet shows the chance the roll uses for the same numbers");
	g_stats[115] = 1;
	Check(SheetShows({1000, 1000, 50, 50}) == 100 && SheetShows({1000, 1000, 50, 50}, FlagBoss) == 55,
	      "ignore target defense counts, but not against a boss");
	g_stats[115] = 0;
	mut::SiteContext site {.structSize = mut::SiteContextSize, .rva = g_hooks[1].rva, .rsi = 42};
	g_hooks[1].callback(&site, nullptr);
	Check(site.rsi == 42, "a line whose chance was not worked out keeps the game's");
}

void Running() {
	const std::string report = Install(InstallRunningDefense);
	Check(report.find("to-hit roll on runners on") != std::string::npos && g_hooks.size() == 1 && At_(0, RunCode, 8),
	      "the melee run check's site hooks");
	mut::SiteContext site {.structSize = mut::SiteContextSize, .rva = g_hooks[0].rva};
	g_hooks[0].callback(&site, nullptr);
	Check(site.resumeRva == Rva(RunCode) + 0x10 && RunCode[0x10] == 0x48 && RunCode[0x11] == 0x8b && RunCode[0x12] == 0xce,
	      "it goes on where a monster defender does");
}

}  // namespace

int main() {
	plog::Init(&Context, "check");
	Services();
	ToHit();
	NestedRolls();
	Sheet();
	Running();
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
