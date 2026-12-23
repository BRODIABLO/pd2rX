// pd2rX (BRODIABLO/Diablo#1389): a ShadowMaster pet picks no skill it has no animation sequence for.
//
// The init of monai row 106 (Valkyrie, Decoy, Shadow Master) copies the owner's class skills to the pet, each in the
// mode of its monanim column. For the Amazon's class skills that is mode 14, a sequence, and a monster has a sequence
// only for the skills in its own monstats slots. PD2 leaves aitype blank on them, so the think (0x5cd740) never picks
// one. pd2rX sets aitype on five for the Amazon Soul, which has them in its slots (amazon-soul.toml); the pets then
// picked them too, and D2R stopped on `ptUnit->hAnimSequence`.
// The think scores each skill by the aitype it reads at 0x5cdfed. The site hook there answers 0, PD2's blank, when the
// skill is cast in mode 14 and D2R's own lookup (0x33dbc0) finds no sequence for it on this monster. Every other skill,
// and every skill in the monster's slots, keeps its aitype. No SDK service changes what a monster AI may pick.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"
#include "site_hook.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

using SequenceNumberFn = int32_t (*)(d2r::Unit* unit, const void* skill) noexcept;  // 0: none for this unit
SequenceNumberFn g_sequenceNumber = nullptr;

constexpr int32_t ModeSequence = 14;
constexpr int SkillRecord = 0x00, SkillMode = 0x10;  // the unit's skill
constexpr int RecordAiType = 0x2d8;
constexpr int FrameSkill = -0x38;  // the think's current skill, from rbp

// movzx eax, byte [r14+0x2d8] (the site); sub ebx,edx; dec eax; cmp eax,0xc; ja (a blank aitype scores 0)
constexpr const char* AiTypePattern = "41 0F B6 86 D8 02 00 00 2B DA FF C8 83 F8 0C 0F 87";
constexpr uint32_t AiTypeSize = 8;
// 0x33dbc0, D2R's sequence number of (unit, skill), from its entry to its assert's line number
constexpr const char* SequencePattern =
	"48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 48 83 EC 20 48 8B DA 48 8B F9 48 85 C9 74 05 48 85 D2 75 26 48 8D 4C 24 30 C6 44 24 "
	"30 00 E8 ?? ?? ?? ?? 84 C0 74 01 CC 48 85 FF 0F 84 ?? ?? ?? ?? 48 85 DB 0F 84 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 41 B8 C4 05 00 00";

std::atomic<int32_t> g_logged[8] {};  // monster classes logged once a session, as class + 1

void LogFirst(int32_t classId, int32_t skillId) noexcept {
	for (auto& slot : g_logged) {
		int32_t seen = slot.load(std::memory_order_relaxed);
		if (seen == 0 && slot.compare_exchange_strong(seen, classId + 1)) {
			plog::Info("summon-sequence-skills: monster class %d has no sequence for skill %d and does not pick it", classId, skillId);
			return;
		}
		if (seen == classId + 1) {
			return;
		}
	}
}

void __cdecl BeforeAiType(D2RL::Mutations::SiteContext* site, void*) noexcept {
	const auto* record = reinterpret_cast<const uint8_t*>(site->r14);
	const void* skill = d2r::At<const void*>(reinterpret_cast<const void*>(site->rbp), FrameSkill);
	if (record[RecordAiType] == 0 || skill == nullptr || d2r::At<const uint8_t*>(skill, SkillRecord) != record ||
	    d2r::At<int32_t>(skill, SkillMode) != ModeSequence) {
		return;
	}
	auto* pet = reinterpret_cast<d2r::Unit*>(site->rdi);
	if (g_sequenceNumber(pet, skill) != 0) {
		return;
	}
	site->rax = 0;
	site->resumeRva = site->rva + AiTypeSize;
	LogFirst(d2r::At<int32_t>(pet, d2r::rva::UnitClassId), d2r::At<uint16_t>(record, 0));
}

constexpr sitehook::Site AiTypeSites[] = {{"skill aitype", AiTypePattern, 0, AiTypeSize, BeforeAiType}};

}  // namespace

auto InstallSummonSequenceSkills(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	char why[96] = "no sequence lookup";
	uint64_t lookup = 0;
	bool on = false;
	if (sigscan::ScanUnique(context->exeBase, SequencePattern, 0, &lookup) == 1) {
		g_sequenceNumber = reinterpret_cast<SequenceNumberFn>(context->exeBase + lookup);
		on = sitehook::Install(context, AiTypeSites, std::size(AiTypeSites), why, sizeof(why));
	}
	if (on) {
		plog::Info("summon-sequence-skills: on");
	} else {
		plog::Error("summon-sequence-skills: FAILED (%s): a Valkyrie or Decoy can stop the game", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; summon-sequence-skills%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallSummonSequenceSkills, 10090)
