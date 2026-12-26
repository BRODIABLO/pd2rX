// PD2's magic and rare affix counts (BRODIABLO/Diablo#1484): the three sites, both sides of every item level limit, and
// what turns off when a site or the service is missing.
#include "../core-rules/item/affix_counts.cpp"

#include <Windows.h>

#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace affixcounts;

// The sites as the 1.4.2 image has them, from the match on, in this executable's code
#pragma section(".text")
__declspec(allocate(".text")) extern const uint8_t PrefixCode[] = {
	0x48, 0x8b, 0x09, 0x85, 0xc0, 0x45, 0x8b, 0xc7, 0x89, 0x44, 0x24, 0x28, 0x41, 0x0f, 0x9f, 0xc0,
	0x89, 0x5c, 0x24, 0x20, 0x44, 0x8b, 0xcb, 0x8b, 0xd3, 0xe8, 0x48, 0x81, 0x14, 0x00};
__declspec(allocate(".text")) extern const uint8_t SuffixCode[] = {
	0x44, 0x8b, 0xcb, 0x48, 0x8b, 0x0f, 0x85, 0xc0, 0x89, 0x44, 0x24, 0x28, 0x8b, 0xd3, 0x0f,
	0x4f, 0xeb, 0x44, 0x89, 0x7c, 0x24, 0x20, 0x44, 0x8b, 0xc5, 0xe8, 0x00, 0x81, 0x14, 0x00};
__declspec(allocate(".text")) extern const uint8_t RareCode[] = {
	0x33, 0xdb, 0x45, 0x85, 0xe4, 0x0f, 0x8e, 0xf9, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x84,
	0x24, 0x98, 0x00, 0x00, 0x00, 0x49, 0x81, 0xc5, 0xb4, 0x00, 0x00, 0x00};

int g_failures = 0;
std::string g_log;
std::vector<mut::SiteHookRequest> g_staged, g_hooks;
uint64_t g_refuse = 0;  // the site that fails to stage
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

auto Logged(const char* text) -> bool { return g_log.find(text) != std::string::npos; }

auto Query(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = &g_mutations;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {
	.contextSize = D2RL::PluginContextSize, .api = &Api, .exeBase = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr))};

// An item is its type here
auto FakeIsType(Unit* item, int32_t type) noexcept -> int32_t { return *reinterpret_cast<int32_t*>(item) == type; }

auto Rva(const uint8_t* code) -> uint64_t { return reinterpret_cast<uint64_t>(code) - Context.exeBase; }

auto InstallReport() -> std::string {
	g_staged.clear();
	g_hooks.clear();
	g_log.clear();
	g_cancelled = 0;
	char text[200] = "";
	pd2r::ItemReport report {text, sizeof(text)};
	InstallAffixCounts(&Context, report);
	return text;
}

void Installs() {
	g_mutations.serviceVersion = D2RL::MutationService::AbiVersion;
	g_mutations.serviceSize = D2RL::MutationServiceSize;
	g_mutations.beginTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle*) noexcept {
		g_staged.clear();
		return mut::Result::Success;
	};
	g_mutations.stageSiteHook = [](const D2RL::PluginContext*, mut::TransactionHandle, const mut::SiteHookRequest* request,
	                               mut::OperationHandle*) noexcept {
		if (request->rva == g_refuse) {
			return mut::Result::Conflict;
		}
		g_staged.push_back(*request);
		return mut::Result::Success;
	};
	g_mutations.commit = [](const D2RL::PluginContext*, mut::TransactionHandle, mut::CommitResult*) noexcept {
		g_hooks.insert(g_hooks.end(), g_staged.begin(), g_staged.end());
		return mut::Result::Success;
	};
	g_mutations.cancelTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle) noexcept {
		++g_cancelled;
		return mut::Result::Success;
	};
	Check(InstallReport() == "magic affix count FAILED; rare affix count FAILED" && g_hooks.empty() && Logged("type check was not found"),
	      "without the item type check nothing installs");
	d2r::sig::ItemIsType.state = sigscan::State::Ok;
	d2r::sig::ItemIsType.address = reinterpret_cast<uint64_t>(&FakeIsType);

	g_mutations.serviceSize = D2RL::MutationServiceStageFunctionWrapFieldEnd;
	Check(InstallReport() == "magic affix count FAILED; rare affix count FAILED" && Logged("no site hook service"),
	      "a loader without site hooks is named");
	g_mutations.serviceSize = D2RL::MutationServiceSize;

	g_refuse = Rva(SuffixCode);
	Check(InstallReport() == "magic affix count FAILED; rare affix count" && g_hooks.size() == 1 && g_cancelled == 1,
	      "a refused suffix site leaves the prefix unhooked and rares on");
	g_refuse = Rva(RareCode);
	Check(InstallReport() == "magic affix count; rare affix count FAILED" && g_hooks.size() == 2, "a refused rare site leaves magic on");
	g_refuse = 0;
	Check(InstallReport() == "magic affix count; rare affix count" && g_hooks.size() == 3, "all three sites hook");
	const uint8_t* const sites[] = {PrefixCode + 16, SuffixCode, RareCode};
	for (size_t i = 0; i < 3 && i < g_hooks.size(); ++i) {
		Check(g_hooks[i].rva == Rva(sites[i]) && std::memcmp(g_hooks[i].expectedBytes, sites[i], g_hooks[i].expectedSize) == 0,
		      "the site starts at its instruction");
	}
}

struct Request {
	uint8_t bytes[0x100] = {};
	explicit Request(int32_t level) { std::memcpy(bytes + RequestItemLevel, &level, sizeof(level)); }
};

// Whether both picks of a magic item are forced; -1 when only one is.
auto Forced(int32_t type, int32_t level) -> int {
	Request request(level);
	int32_t* item = &type;
	const auto site = [&] {
		return mut::SiteContext {.structSize = mut::SiteContextSize, .rbp = 0, .rsi = reinterpret_cast<uint64_t>(request.bytes),
		                         .rdi = reinterpret_cast<uint64_t>(&item), .r8 = 0};
	};
	mut::SiteContext prefix = site(), suffix = site();
	g_hooks[0].callback(&prefix, nullptr);
	g_hooks[1].callback(&suffix, nullptr);
	const bool other = prefix.rbp != 0 || suffix.r8 != 0;
	return prefix.r8 == suffix.rbp && !other ? static_cast<int>(prefix.r8) : -1;
}

// The counts 4000 rares roll, one bit per count
auto Rares(int32_t type, int32_t level) -> uint32_t {
	Request request(level);
	uint32_t seed[2] = {12345, 666};
	uint32_t seen = 0;
	for (int i = 0; i < 4000; ++i) {
		mut::SiteContext site {.structSize = mut::SiteContextSize, .rbx = reinterpret_cast<uint64_t>(seed),
		                       .rdi = reinterpret_cast<uint64_t>(&type), .r12 = 3, .r13 = reinterpret_cast<uint64_t>(request.bytes)};
		g_hooks[2].callback(&site, nullptr);
		seen |= 1u << site.r12;
	}
	return seen;
}

void Decides() {
	constexpr int32_t TypeOther = 45, TypeQuiver = 5;
	Check(Forced(TypeOther, 64) == 0 && Forced(TypeOther, 65) == 1, "other magic items from item level 65");
	Check(Forced(TypeQuiver, 64) == 0 && Forced(TypeQuiver, 65) == 1, "quivers too");
	for (const int32_t type : {TypeRing, TypeAmulet, TypeJewel}) {
		Check(Forced(type, 84) == 0 && Forced(type, 85) == 1, "rings, amulets and jewels from 85");
	}
	Check(Forced(TypeCharm, 89) == 0 && Forced(TypeCharm, 90) == 1, "charms from 90");
	Check(Forced(TypeMap, 1) == 1 && Forced(TypeMap, 99) == 1, "maps at every item level");

	constexpr uint32_t Three = 1 << 3, Four = 1 << 4, Five = 1 << 5, Six = 1 << 6;
	Check(Rares(TypeRing, 1) == (Three | Four | Five | Six) && Rares(TypeRing, 44) == (Three | Four | Five | Six), "3 to 6 up to 44");
	Check(Rares(TypeRing, 45) == (Four | Five | Six) && Rares(TypeRing, 64) == (Four | Five | Six), "4 to 6 from 45");
	Check(Rares(TypeRing, 65) == (Five | Six) && Rares(TypeRing, 84) == (Five | Six), "5 or 6 from 65");
	Check(Rares(TypeRing, 85) == Six, "6 from 85");
	Check(Rares(TypeJewel, 1) == Four && Rares(TypeJewel, 99) == Four, "rare jewels always 4");
}

}  // namespace

int main() {
	plog::Init(&Context, "check");
	Installs();
	if (g_hooks.size() == 3) {
		Decides();
	}
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
