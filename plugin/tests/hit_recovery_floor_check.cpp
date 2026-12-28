// The slowest hit recovery (BRODIABLO/Diablo#1965): whatever total the game computes, the rate it derives stays inside
// D2R's assertion, no total divides by zero, and a total D2R already handles is not touched.
#include "../core-rules/skill/hit_recovery_floor.cpp"

#include <cstdio>
#include <string>

namespace {

int g_failures = 0;
D2RL::Stats::StatRule g_rule {};
bool g_accepts = true;

void Check(const char* what, int32_t total, bool ok) {
	std::printf("%s: %s (%d)\n", ok ? "ok" : "FAIL", what, total);
	g_failures += ok ? 0 : 1;
}

void __cdecl Log(const D2RL::PluginContext*, const char*) noexcept {}

auto __cdecl Register(const D2RL::PluginContext*, const D2RL::Stats::StatRule* rule, D2RL::Stats::RuleHandle* handle) noexcept
    -> D2RL::Stats::Result {
	g_rule = *rule;
	*handle = 1;
	return g_accepts ? D2RL::Stats::Result::Success : D2RL::Stats::Result::Unavailable;
}

auto Bounded(int32_t total) -> int32_t {
	D2RL::Stats::StatRuleEvent event {};
	event.statId = g_rule.statId;
	event.nativeValue = event.value = total;
	g_rule.callback(nullptr, &event, g_rule.userData);
	return event.value;
}

D2RL::StatService g_stats {};

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::StatService::Id ? &g_stats : nullptr;
	return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::UnknownService;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

// D2R's arithmetic at 0x350dbe for an animation of base speed 256, or -1 where it stops the game
auto Rate(int32_t total) -> int64_t {
	if (total == -120) {
		return -1;
	}
	const uint32_t sum = static_cast<uint32_t>(50 + 120 * total / (120 + total));
	const int64_t rate = static_cast<int64_t>(sum * 256u) / 100;
	return rate <= 32767 ? rate : -1;
}

}  // namespace

int main() {
	g_stats.serviceSize = D2RL::StatServiceSize;
	g_stats.serviceVersion = D2RL::StatService::AbiVersion;
	g_stats.registerStatRule = Register;
	char report[256] = "start";
	Check("the rule installs", 0, InstallHitRecoveryFloor(&Context, report, sizeof(report)) && std::string(report).find("on") != std::string::npos);
	Check("the rule is for item_fastergethitrate, players and monsters", static_cast<int32_t>(g_rule.statId),
	      g_rule.structSize == D2RL::Stats::StatRuleSize && g_rule.flags == 0 && g_rule.statId == 99 &&
	          g_rule.unitMask == (D2RL::Stats::RulePlayers | D2RL::Stats::RuleMonsters));

	Check("D2R alone stops at -36 and not at -35", 0, Rate(-35) >= 0 && Rate(-36) < 0 && Rate(-120) < 0);
	for (const int32_t total : {-36, -60, -119, -120, -121, -400}) {
		Check("a total D2R stops on counts as the slowest", total, Bounded(total) == pd2r::hit_recovery::SlowestTotal && Rate(Bounded(total)) >= 0);
	}
	for (const int32_t total : {pd2r::hit_recovery::SlowestTotal, -20, 0, 30, 200}) {
		Check("a total from the slowest up is not touched", total, Bounded(total) == total);
	}
	for (int32_t total = -400; total < 400; ++total) {
		if (Rate(Bounded(total)) < Rate(Bounded(total - 1)) || Rate(Bounded(total)) < 0) {
			Check("a lower total is never faster", total, false);
		}
	}

	g_accepts = false;
	Check("a refused rule is reported", 0, !InstallHitRecoveryFloor(&Context, report, sizeof(report)) && std::string(report).find("FAILED") != std::string::npos);
	return g_failures == 0 ? 0 : 1;
}
