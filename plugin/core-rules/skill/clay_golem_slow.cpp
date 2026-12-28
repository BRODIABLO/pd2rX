// Clay Golem's slow leaves the prime evils alone, as PD2's other slows do (#3988).
//
// A monster that strikes a Clay Golem is slowed by the golem's aura event 27. PD2 writes its own function (ProjectDiablo.dll
// 0x10347300 in PD2.gpr, 0x10347310 installed) over 1.13c's, as it does for the other slow event, item Slow's 19, which
// returns 0 on a monster with monstats `primeevil` (D2Common #10278) and else runs vanilla (#2004). That 27 has the same
// test is inferred from 19 and Slow Missiles (#2219), not read.
//
// pd2rX: PD2R redirects a call inside D2R's own event 27 (3.4 0x55b6a0). The loader runs the event functions from its own
// table, so the SDK's item effect listener decides here: event 27 is skipped when a prime evil strikes the golem.
#include "common.h"
#include "registry.h"

#include "../sdk_functions/item_effects.h"
#include "log.h"
#include "slow_immunity.h"

#include <cstdio>
#include <cstring>

namespace {

constexpr uint32_t ClayGolemSlow = 27;
const D2RL::PluginContext* g_context = nullptr;

// call.target is the monster (or player) that struck the golem
auto OnGolemStruck(const item_effects::Call& call) noexcept -> bool {
	return call.targetId.type == D2RL::Lifecycle::UnitType::Monster && pd2::slow::PrimeEvil(g_context, call.targetId).value_or(false);
}

}  // namespace

auto InstallClayGolemSlow(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	g_context = context;
	const bool on = item_effects::Add(context, ClayGolemSlow, OnGolemStruck);
	plog::Info("clay-golem-slow: skip prime evils %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; clay-golem-slow: skip prime evils %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallClayGolemSlow, 800)
