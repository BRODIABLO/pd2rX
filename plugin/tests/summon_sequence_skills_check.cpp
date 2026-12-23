// A ShadowMaster pet picks no skill it has no sequence for (BRODIABLO/Diablo#1389). The two crashes had a Valkyrie and a
// Decoy cast the owner's Lightning Fury in mode 14, which is not in their monstats slots. The site hook is found in the
// 1.4.2 bytes; these pets then see that skill as PD2's blank aitype, and the Amazon Soul, which has it, keeps it.
#include "../core-rules/skill/summon_sequence_skills.cpp"

#define NOMINMAX
#include <Windows.h>

#include <string>
#include <vector>

namespace {

namespace mut = D2RL::Mutations;

// The code at the site and in the sequence number lookup as the 1.4.2 image has them, in this executable's code
#pragma section(".text")
__declspec(allocate(".text")) extern const uint8_t ThinkCode[] = {
	0x03, 0xd0, 0x41, 0x0f, 0xb6, 0x86, 0xd8, 0x02, 0x00, 0x00, 0x2b, 0xda, 0xff, 0xc8, 0x83, 0xf8, 0x0c, 0x0f, 0x87, 0xf8, 0x01, 0x00, 0x00};
__declspec(allocate(".text")) extern const uint8_t LookupCode[] = {
	0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec,
	0x20, 0x48, 0x8b, 0xda, 0x48, 0x8b, 0xf9, 0x48, 0x85, 0xc9, 0x74, 0x05, 0x48, 0x85, 0xd2, 0x75, 0x26, 0x48, 0x8d,
	0x4c, 0x24, 0x30, 0xc6, 0x44, 0x24, 0x30, 0x00, 0xe8, 0x1d, 0x92, 0xff, 0xff, 0x84, 0xc0, 0x74, 0x01, 0xcc, 0x48,
	0x85, 0xff, 0x0f, 0x84, 0xa7, 0x00, 0x00, 0x00, 0x48, 0x85, 0xdb, 0x0f, 0x84, 0x9e, 0x00, 0x00, 0x00, 0x48, 0x8b,
	0xcf, 0xe8, 0xbe, 0xdd, 0x00, 0x00, 0x41, 0xb8, 0xc4, 0x05, 0x00, 0x00};
constexpr size_t SiteAt = 2;

int g_failures = 0;
std::string g_log;
std::vector<mut::SiteHookRequest> g_hooks;
bool g_refuse = false;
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

auto Install() -> std::string {
	g_hooks.clear();
	g_log.clear();
	char report[160] = "rules";
	const bool on = InstallSummonSequenceSkills(&Context, report, sizeof(report));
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
		return g_refuse ? mut::Result::Unsupported : mut::Result::Success;
	};
	g_mutations.cancelTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle) noexcept { return mut::Result::Success; };
	g_refuse = true;
	Check(Install() == "rules; summon-sequence-skills FAILED|0" && Logged("can stop the game") == 1, "a refused site is an error in the log");
	g_refuse = false;
	Check(Install() == "rules; summon-sequence-skills|1" && g_hooks.size() == 1, "the site hooks");
	const uint8_t* site = ThinkCode + SiteAt;
	Check(g_hooks[0].rva == reinterpret_cast<uint64_t>(site) - Context.exeBase && g_hooks[0].expectedSize == 8 && site[8] == 0x2b,
	      "the site is the aitype read, up to the next instruction");
	Check(reinterpret_cast<uint64_t>(g_sequenceNumber) == reinterpret_cast<uint64_t>(LookupCode), "the lookup's entry");
}

constexpr int32_t Valkyrie = 357, Decoy = 949, ShadowMaster = 418, AmazonSoul = 1340;
constexpr uint16_t LightningFury = 35, DragonClaw = 260, FistsOfFire = 259;
int g_lookups = 0;

// D2R's lookup for a monster: the sequence of the monstats slot that holds the skill, else 0
auto SequenceNumber(d2r::Unit* unit, const void* skill) noexcept -> int32_t {
	++g_lookups;
	const int32_t classId = d2r::At<int32_t>(unit, d2r::rva::UnitClassId);
	const uint16_t id = d2r::At<uint16_t>(d2r::At<const void*>(skill, 0), 0);
	return (classId == AmazonSoul && id == LightningFury) || (classId == ShadowMaster && id == DragonClaw) ? 9 : 0;
}

// The aitype the think scores the skill with, after the hook
auto AiType(int32_t classId, uint16_t skillId, int32_t mode, uint8_t aiType) -> int {
	alignas(8) uint8_t pet[0x200] = {}, record[0x300] = {}, skill[0x60] = {}, frame[0x40] = {};
	std::memcpy(pet + d2r::rva::UnitClassId, &classId, sizeof(classId));
	std::memcpy(record, &skillId, sizeof(skillId));
	record[0x2d8] = aiType;
	const uint8_t* recordAt = record;
	std::memcpy(skill, &recordAt, sizeof(recordAt));
	std::memcpy(skill + 0x10, &mode, sizeof(mode));
	const uint8_t* skillAt = skill;
	std::memcpy(frame + 0x40 - 0x38, &skillAt, sizeof(skillAt));
	mut::SiteContext site {.structSize = mut::SiteContextSize, .rva = g_hooks[0].rva, .rax = 0x55};
	site.rbp = reinterpret_cast<uint64_t>(frame + 0x40);
	site.rdi = reinterpret_cast<uint64_t>(pet);
	site.r14 = reinterpret_cast<uint64_t>(record);
	g_hooks[0].callback(&site, g_hooks[0].userData);
	if (site.resumeRva == 0) {
		return aiType;  // D2R's own read runs
	}
	return site.resumeRva == g_hooks[0].rva + 8 ? static_cast<int>(site.rax) : -1;
}

void Picks() {
	g_sequenceNumber = &SequenceNumber;
	Check(AiType(Valkyrie, LightningFury, 14, 11) == 0, "the Valkyrie does not pick the owner's Lightning Fury");
	Check(AiType(Decoy, LightningFury, 14, 11) == 0, "the Decoy does not pick the owner's Lightning Fury");
	Check(AiType(AmazonSoul, LightningFury, 14, 11) == 11, "the Amazon Soul keeps Lightning Fury");
	Check(AiType(ShadowMaster, DragonClaw, 14, 4) == 4, "the Shadow Master keeps Dragon Claw");
	g_lookups = 0;
	Check(AiType(ShadowMaster, FistsOfFire, 4, 4) == 4 && g_lookups == 0, "a skill outside the sequence mode is left alone");
	Check(AiType(Valkyrie, 33, 14, 0) == 0 && g_lookups == 0, "a blank aitype is left alone");
	AiType(Valkyrie, LightningFury, 14, 11);
	Check(Logged("monster class 357 has no sequence for skill 35") == 1 && Logged("monster class 949") == 1 && Logged("class 1340") == 0,
	      "each monster class is logged once a session");
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	plog::Init(&Context, "check");
	Installs();
	Picks();
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
