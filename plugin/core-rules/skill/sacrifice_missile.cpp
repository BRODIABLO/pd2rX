// The missile of the missile damage call in progress, for Multiple Shot's hit effects (item/crushing_blow.cpp,
// MultipleShotHitEvents), which run inside that call and get only the shooter.
//
// Sacrifice's missile kills (#2043) and the sentries' pierce (#3364) used this hook and one on AreaApply. Both now take
// the missile from D2RLoader's hit identity (sacrifice.cpp, sentry_pierce.cpp; BRODIABLO/Diablo#1422), and AreaApply is
// no longer hooked. No event of the loader reaches HitEvents' caller with its missile, so this entry hook stays for
// Multiple Shot alone.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig_hook.h"

#include <cstdio>
#include <cstring>

namespace {

using d2r::Game;
using d2r::Unit;

// The missile damage function (game, missile or unit, defender, block): push rbx/rdi/r14/r15 / sub rsp,0x38 /
// mov rbx,r9 .. the unit-type test (one match in 93847)
constexpr const char* MissileDamagePattern =
    "40 53 57 41 56 41 57 48 83 ec 38 49 8b d9 4d 8b f8 48 8b fa 4c 8b f1 48 85 d2 74 ?? 48 8b ca e8 ?? ?? ?? ?? 83 f8 "
    "03";
constexpr uint8_t MissileDamageEntry[] = {0x40, 0x53, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xec, 0x38, 0x49, 0x8b, 0xd9};
constexpr int32_t UnitMissile = 3;

using DealFn = uint64_t (*)(Game*, Unit*, Unit*, void*) noexcept;
DealFn g_missileDamage = nullptr;
thread_local Unit* t_missile = nullptr;

auto MissileDamage(Game* game, Unit* unit, Unit* defender, void* block) noexcept -> uint64_t {
	Unit* const outer = t_missile;
	t_missile = unit != nullptr && d2r::At<int32_t>(unit, d2r::rva::UnitType) == UnitMissile ? unit : nullptr;
	const uint64_t result = g_missileDamage(game, unit, defender, block);
	t_missile = outer;
	return result;
}

}  // namespace

auto SacrificeKillMissile() noexcept -> Unit* {
	return t_missile;
}

auto InstallSacrificeMissile(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = sigscan::HookBySignature(context, "MissileDamage", MissileDamagePattern, 0, MissileDamageEntry,
	                                         sizeof(MissileDamageEntry), reinterpret_cast<void*>(&MissileDamage),
	                                         reinterpret_cast<void**>(&g_missileDamage));
	plog::Info("multiple shot: missile of the hit %s", on ? "on" : "FAILED (missile damage signature or bytes)");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; multiple shot missile%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallSacrificeMissile, 210)
