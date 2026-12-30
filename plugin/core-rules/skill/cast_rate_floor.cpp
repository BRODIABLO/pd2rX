// A faster cast rate total of -55 or lower no longer stops the game (BRODIABLO/Diablo#1970).
//
// D2R sets the cast speed at 0x350c14: (100 + effective) * base / 100, effective = 120 * total / (120 + total), at most
// 175. From a total of -55 down that is negative, and Units.cpp:3819 `nAnimRate >= 0 && nAnimRate <= 32767` stops the
// game; -120 divides by zero. Decrepify takes up to 60, a map up to 35.
//
// 0x350c1c is the one place that reads this rate, for a player's cast (mode 10), a player's sequence cast (mode 18 with
// seqtrans SC), a monster's cast (mode 7), and any of them when a curse or chill recalculates the speed (0x350b40).
//
// The SDK's stat rule (StatService, PluginSDK 0.4.0) covers them all: it bounds the total when the game computes it, and
// the game stores the result, so no hook. A total at or above the floor is left as it is. Chill's own cast rate loss
// (item/patches.cpp ChillCastAdd) is 0 on a negative total and stops at 0 on any other, so it needs no order with this.
#include "cast_rate_floor.h"

#include "log.h"
#include "registry.h"

#include <D2RLPlugin/stats.h>

#include <cstdio>
#include <cstring>

namespace {

void __cdecl FloorTotal(const D2RL::PluginContext*, D2RL::Stats::StatRuleEvent* event, void*) noexcept {
	event->value = pd2r::cast_rate::Floor(event->value);
}

}  // namespace

auto InstallCastRateFloor(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const D2RL::StatService* stats = nullptr;
	D2RL::Stats::StatRule rule {};
	rule.structSize = D2RL::Stats::StatRuleSize;
	rule.priority = -1000;  // after any other rule for this stat
	rule.statId = pd2r::cast_rate::FasterCastRate;
	rule.unitMask = D2RL::Stats::RulePlayers | D2RL::Stats::RuleMonsters;
	rule.callback = &FloorTotal;
	D2RL::Stats::RuleHandle handle {};
	const bool on = context->QueryService(&stats) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasStatServiceField(stats, D2RL::StatServiceRequiredSize) &&
	                stats->registerStatRule(context, &rule, &handle) == D2RL::Stats::Result::Success;
	char line[128];
	std::snprintf(line, sizeof(line), "cast-rate: slowest total %d %s", pd2r::cast_rate::SlowestTotal, on ? "on" : "FAILED");
	plog::Info("%s", line);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; %s", line);
	}
	return on;
}

PD2R_RULE(InstallCastRateFloor, 10181)
