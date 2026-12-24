#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <D2RLPlugin/mutations.h>
#include <Windows.h>

#include <cstdio>
#include <cstring>

namespace {

using d2r::Game;
using d2r::Unit;

constexpr int32_t CloakOfShadows = 264;
constexpr int32_t SrvDoCloakSlot = 47;
// Both PD2 srvdo 47 sets (#2220), resolved by name through merge/ids-levels.tsv.
constexpr int32_t RestrictedLevels[] = {
    133, 134, 135, 136,  // Pandemonium mini-ubers and Uber Tristram
    170,                 // Dclone's Pandemonium Fortress (PD2 137)
    189, 190,            // Realm and Hole of Terror (PD2 164–165)
    194, 195,            // Sanctuary of Sin and Black Abyss (PD2 171–172)
    197, 198, 199, 200,  // Zhar Library, Rivers, Ice and Kurast (PD2 176–179)
    201,                 // Outer Void (PD2 180)
    202, 203,            // Hellcaves and Hellcave Fortress (PD2 181–182)
    204, 205,            // Fallen Gardens and Diamond Gate (PD2 183–184)
    206, 207,            // Kanemith Outside and Dungeon (PD2 186–187)
    210, 212,            // Imperial Palace and its boss room (PD2 192, 194)
    213, 214,            // Ureh City and Nemyr Monastery (PD2 195–196)
    224, 225, 226,       // Rathma's Necropolis stages (PD2 161–163)
    227, 228,            // Lucion Arena and Vault (PD2 188–189)
};

constexpr auto RefusesCloak(int32_t skillId, int32_t levelId) noexcept -> bool {
	if (skillId != CloakOfShadows) {
		return false;
	}
	for (const int32_t restricted : RestrictedLevels) {
		if (levelId == restricted) {
			return true;
		}
	}
	return false;
}

static_assert(RefusesCloak(264, 133) && RefusesCloak(264, 134) && RefusesCloak(264, 135) && RefusesCloak(264, 136));
static_assert(RefusesCloak(264, 170));
static_assert(RefusesCloak(264, 189) && RefusesCloak(264, 190) && RefusesCloak(264, 194) && RefusesCloak(264, 195));
static_assert(RefusesCloak(264, 197) && RefusesCloak(264, 198) && RefusesCloak(264, 199) && RefusesCloak(264, 200));
static_assert(RefusesCloak(264, 201) && RefusesCloak(264, 202) && RefusesCloak(264, 203));
static_assert(RefusesCloak(264, 204) && RefusesCloak(264, 205) && RefusesCloak(264, 206) && RefusesCloak(264, 207));
static_assert(RefusesCloak(264, 210) && RefusesCloak(264, 212) && RefusesCloak(264, 213) && RefusesCloak(264, 214));
static_assert(RefusesCloak(264, 224) && RefusesCloak(264, 225) && RefusesCloak(264, 226));
static_assert(RefusesCloak(264, 227) && RefusesCloak(264, 228));
static_assert(!RefusesCloak(264, 137) && !RefusesCloak(264, 145) && !RefusesCloak(264, 150));
static_assert(!RefusesCloak(264, 2) && !RefusesCloak(264, 188) && !RefusesCloak(264, 211));
static_assert(!RefusesCloak(264, 215) && !RefusesCloak(264, 220) && !RefusesCloak(264, 231));
static_assert(!RefusesCloak(612, 197) && !RefusesCloak(253, 197));  // ZharCloak and Psychic Hammer

SrvDoFn g_original = nullptr;
D2RL::Reimplementations::GetLevelIdFromUnitFn g_getLevel = nullptr;

// Refuse the player skill before it applies states. ZharCloak keeps the stock handler (#2298).
auto SrvDoCloak(Game* game, Unit* caster, int32_t skillId, int32_t skillLevel) noexcept -> int64_t {
	if (RefusesCloak(skillId, skillId == CloakOfShadows ? g_getLevel(reinterpret_cast<const D2RL::Native::Unit*>(caster)) : 0)) {
		static std::atomic<bool> seen {false};
		LogFirst(seen, "uber cloak restriction: Cloak of Shadows refused in area %d",
		         g_getLevel(reinterpret_cast<const D2RL::Native::Unit*>(caster)));
		return 0;
	}
	return g_original(game, caster, skillId, skillLevel);
}

auto PatchCloakSlot(const D2RL::PluginContext* context, uint64_t original) noexcept -> bool {
	using namespace D2RL::Mutations;
	const D2RL::MutationService* mutations = nullptr;
	TransactionHandle transaction = 0;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRequiredSize) ||
	    mutations->beginTransaction(context, &transaction) != Result::Success) {
		return false;
	}

	const auto replacement = reinterpret_cast<uint64_t>(&SrvDoCloak);
	const BytePatchRequest patch{
	    .structSize = BytePatchRequestSize,
	    .rva = d2r::sig::SrvDoTable.rva + SrvDoCloakSlot * sizeof(original),
	    .expected = &original,
	    .expectedSize = sizeof(original),
	    .bytes = &replacement,
	    .size = sizeof(replacement)};
	OperationHandle operation = 0;
	CommitResult result{.structSize = CommitResultSize};
	if (mutations->stageBytePatch(context, transaction, &patch, &operation) != Result::Success ||
	    mutations->commit(context, transaction, &result) != Result::Success) {
		mutations->cancelTransaction(context, transaction);
		return false;
	}
	return true;
}

}  // namespace

auto InstallUberCloakRestriction(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const auto core = GetModuleHandleA(D2RL::CoreExports::CoreDllName);
	if (core != nullptr) {
		g_getLevel = reinterpret_cast<D2RL::Reimplementations::GetLevelIdFromUnitFn>(
		    GetProcAddress(core, D2RL::Reimplementations::GetLevelIdFromUnitInfo.name));
	}

	// The SDK provides the caster's level, but has no callback to veto srvdo 47.
	// Match its body past the prologue and require the signature-resolved slot to hold that exact function.
	constexpr char Pattern[] =
	    "48 33 c4 48 89 45 f0 4c 8b e2 44 89 4c 24 64 4c 8b f1 41 8b d0 0f b6 89 06 01 00 00 41 8b f9 45 8b e8 e8";
	uint64_t originalRva = 0;
	bool on = false;
	if (g_getLevel != nullptr && d2r::sig::SrvDoTable.state == sigscan::State::Ok &&
	    sigscan::ScanUnique(context->exeBase, Pattern, -0x20, &originalRva) == 1) {
		const auto original = context->exeBase + originalRva;
		g_original = reinterpret_cast<SrvDoFn>(original);
		on = PatchCloakSlot(context, original);
	}

	plog::Info("uber cloak restriction: %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; uber cloak restriction %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallUberCloakRestriction, 470)
