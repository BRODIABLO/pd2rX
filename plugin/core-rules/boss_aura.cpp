// Aura-enchanted bosses pick their aura as PD2 does (#1830).
//
// PD2 (ProjectDiablo.dll 0x1036f8e0 in PD2.gpr, over 1.13c D2Game +0x24e4d) gives a umod 30 boss: monster 704
// Conviction 20 (as vanilla); superunique 37 (Lord De Seis, monster data +0x26) Mon Fanaticism; every other boss a
// uniform pick, on a seed made from the monster's name seed, from eight monster auras (vector 0x105de940, PD2 skills
// 472, 473, 474, 416, 476, 477, 478, 479), at level clamp(mlvl / 7, 1, 13).
//
// The Encounter service's decideAura (loader 1.4, ABI 5) gets the roll for a unique with Aura Enchanted; the part gives
// it PD2's primary aura and the loader keeps the second one. The SDK's ModifierPolicy can only narrow the loader's own
// 10 auras (AuraSkillIds), so the decision sets the skill and level itself. Monster 704, any failed lookup (no monster
// data, a bank without the skill) and a failed install keep the loader's native auras.
#include "boss_aura.h"
#include "part_registry.h"

#include <D2RLPlugin/encounters.h>

#include "log.h"
#include "pd2_engine.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <iterator>

namespace {

using d2r::At;
using d2r::Unit;

// PD2's list in merged skills.txt ids (merge/ids-skills.tsv): Mon Conviction, Mon Fanaticism, Mon Holy Shock,
// MonHolyFreeze, Mon Holy Fire, Mon Might, Mon Concentration, Mon Vigor (tools/tests/test_boss_aura.py checks the names)
constexpr int32_t AuraList[] = {541, 542, 543, 365, 545, 546, 547, 548};
constexpr int32_t MonFanaticism = 542;
constexpr uint16_t LordDeSeis = 37;     // superuniques.txt row PD2 tests (0x25)
constexpr int32_t ClassConvictionBoss = 704;  // keeps Conviction 20 (the loader's and PD2's own branch)
constexpr int MonDataNameSeed = 0x18;   // u16, read by 0x38e370 (1.13c +0x14)
constexpr int MonDataSuperUnique = 0x2a;  // u16 superunique row, read by 0x38e3d0 (1.13c +0x26)
constexpr int32_t StatLevel = 12;

std::atomic<uint32_t> g_picks {0};

// PD2's skill and level for the boss, or skill -1 to keep the loader's handler
auto Pd2Pick(Unit* unit, int32_t* level) noexcept -> int32_t {
	const auto* data = At<const uint8_t*>(unit, d2r::rva::UnitData);
	if (data == nullptr) {
		return -1;
	}
	uint32_t seed[2] = {At<uint16_t>(data, MonDataNameSeed), 0x29a};  // D2R's and PD2's seed init
	const int32_t skill = At<uint16_t>(data, MonDataSuperUnique) == LordDeSeis
	                          ? MonFanaticism
	                          : AuraList[d2r::RandomBelow(seed, static_cast<uint32_t>(std::size(AuraList)))];
	const uint8_t bank = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(unit);
	if (d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::GetSkillRecord)(bank, skill) == nullptr) {
		return -1;
	}
	const int32_t mlvl = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, StatLevel, 0);
	*level = std::clamp(mlvl / 7, 1, 13);
	++g_picks;
	return skill;
}

auto DecideAura(const D2RL::PluginContext*, const D2RL::Encounters::AuraRequest* request,
                D2RL::Encounters::AuraDecision* decision, void*) noexcept -> D2RL::Encounters::Result {
	if (request == nullptr || decision == nullptr || request->unit == nullptr || request->classId == ClassConvictionBoss) {
		return D2RL::Encounters::Result::Unsupported;
	}
	int32_t level = 0;
	const int32_t skill = Pd2Pick(reinterpret_cast<Unit*>(request->unit), &level);
	if (skill < 0) {
		return D2RL::Encounters::Result::Unsupported;
	}
	decision->auras[0] = {skill, level};  // auras[1] stays the loader's, as D2R gives a monster with flag 0x200
	return D2RL::Encounters::Result::Success;
}

// The loader takes decideAura only from a registration with decideHerald and decideBoss set; these keep its own rules.
auto KeepHerald(const D2RL::PluginContext*, const D2RL::Encounters::HeraldRequest*, D2RL::Encounters::HeraldDecision*,
                void*) noexcept -> D2RL::Encounters::Result {
	return D2RL::Encounters::Result::Unsupported;
}

auto KeepBoss(const D2RL::PluginContext*, const D2RL::Encounters::BossRequest*, D2RL::Encounters::BossDecision*,
              void*) noexcept -> D2RL::Encounters::Result {
	return D2RL::Encounters::Result::Unsupported;
}

}  // namespace

sigscan::Entry* const BossAuraUses[3] = {&d2r::sig::UnitDataFlag, &d2r::sig::GetSkillRecord, &d2r::sig::UnitStat};

void InstallBossAura(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::EncounterService* encounters = nullptr;
	D2RL::Encounters::ProviderHandle handle = D2RL::Encounters::InvalidProviderHandle;
	const D2RL::Encounters::ProviderRegistration registration {.structSize = D2RL::Encounters::ProviderRegistrationSize,
	                                                           .decideHerald = KeepHerald,
	                                                           .decideBoss = KeepBoss,
	                                                           .decideAura = DecideAura};
	const bool ok = context->QueryService(&encounters) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasEncounterServiceField(encounters, D2RL::EncounterServiceRequiredSize) &&
	                encounters->registerProvider(context, &registration, &handle) == D2RL::Encounters::Result::Success;
	std::snprintf(report, size, "%d/1 installed: boss aura pick%s", ok ? 1 : 0, ok ? "" : " FAILED (encounter service)");
}

void BossAuraState(const parts::Part& part, char* out, size_t size) noexcept {
	std::snprintf(out, size, "%s: %s; PD2 aura picks %u", part.word, part.report, g_picks.load());
}

namespace {

parts::PartReg g_part(150, "bosses", InstallBossAura, BossAuraUses, BossAuraState);

}  // namespace
