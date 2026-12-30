// A faster hit recovery total of -36 or lower no longer stops the game (BRODIABLO/Diablo#1965).
//
// D2R sets the hit recovery speed at 0x350dbe, for players (mode 4) and monsters (mode 3, mercenaries included):
// (50 + effective) * base / 100, effective = 120 * total / (120 + total). From a total of -36 down that is negative, and
// Units.cpp:3847 `nAnimRate >= 0 && nAnimRate <= 32767` stops the game; -120 divides by zero. Map suffixes take up to 60
// from the player's total. The block also adds stat 212 (passive_mastery_gethit_rate), which no row of the mod grants.
//
// The SDK's stat rule (StatService, PluginSDK 0.4.0) covers it: it bounds the total before the game reads it, on the host's
// and the client's copy, so no hook. A total at or above the floor is left as it is.
#include "hit_recovery_floor.h"

#include "log.h"
#include "registry.h"

#include <D2RLPlugin/stats.h>

#include <cstdio>
#include <cstring>

namespace {

void __cdecl FloorTotal(const D2RL::PluginContext*, D2RL::Stats::StatRuleEvent* event, void*) noexcept {
	event->value = pd2r::hit_recovery::Floor(event->value);
}

}  // namespace

auto InstallHitRecoveryFloor(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const D2RL::StatService* stats = nullptr;
	D2RL::Stats::StatRule rule {};
	rule.structSize = D2RL::Stats::StatRuleSize;
	rule.priority = -1000;  // after any other rule for this stat
	rule.statId = pd2r::hit_recovery::FasterHitRecovery;
	rule.unitMask = D2RL::Stats::RulePlayers | D2RL::Stats::RuleMonsters;
	rule.callback = &FloorTotal;
	D2RL::Stats::RuleHandle handle {};
	const bool on = context->QueryService(&stats) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasStatServiceField(stats, D2RL::StatServiceRequiredSize) &&
	                stats->registerStatRule(context, &rule, &handle) == D2RL::Stats::Result::Success;
	char line[128];
	std::snprintf(line, sizeof(line), "hit-recovery: slowest total %d %s", pd2r::hit_recovery::SlowestTotal, on ? "on" : "FAILED");
	plog::Info("%s", line);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; %s", line);
	}
	return on;
}

PD2R_RULE(InstallHitRecoveryFloor, 10180)
