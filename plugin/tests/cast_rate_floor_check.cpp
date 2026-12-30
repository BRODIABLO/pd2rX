// The slowest cast (BRODIABLO/Diablo#1970): whatever total the game computes, for a player or a monster, with chill before
// or after a curse, the rate it derives stays inside D2R's assertion and no total divides by zero.
#include "../core-rules/skill/cast_rate_floor.cpp"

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

// D2R's arithmetic at 0x350c14 for an animation of base speed 256, or -1 where it stops the game
auto Rate(int32_t total) -> int64_t {
	if (total == -120) {
		return -1;
	}
	const int32_t percent = 100 + 120 * total / (120 + total);
	const uint32_t sum = static_cast<uint32_t>(percent > 175 ? 175 : percent);
	const int64_t rate = static_cast<int64_t>(sum * 256u) / 100;
	return rate <= 32767 ? rate : -1;
}

// The unit's total as the game stores it: the rule only runs for the unit types of its mask
auto Total(uint32_t unit, int32_t sum) -> int32_t { return (g_rule.unitMask & unit) != 0 ? Bounded(sum) : sum; }

// ChillCastAdd of core-rules/item/patches.cpp: what a chill of v adds to a unit whose stored total is fcr
auto ChillCastAdd(int32_t fcr, int32_t v) -> int32_t { return fcr < 0 ? 0 : fcr > -v ? v : -fcr; }

}  // namespace

int main() {
	g_stats.serviceSize = D2RL::StatServiceSize;
	g_stats.serviceVersion = D2RL::StatService::AbiVersion;
	g_stats.registerStatRule = Register;
	char report[256] = "start";
	Check("the rule installs", 0, InstallCastRateFloor(&Context, report, sizeof(report)) && std::string(report).find("on") != std::string::npos);
	Check("the rule is for item_fastercastrate, players and monsters", static_cast<int32_t>(g_rule.statId),
	      g_rule.structSize == D2RL::Stats::StatRuleSize && g_rule.flags == 0 && g_rule.statId == 105 &&
	          g_rule.unitMask == (D2RL::Stats::RulePlayers | D2RL::Stats::RuleMonsters));

	Check("D2R alone stops at -55 and not at -54", 0, Rate(-54) >= 0 && Rate(-55) < 0 && Rate(-120) < 0);
	for (const uint32_t unit : {D2RL::Stats::RulePlayers, D2RL::Stats::RuleMonsters}) {
		const char* who = unit == D2RL::Stats::RulePlayers ? "player" : "monster";
		std::printf("-- %s\n", who);
		for (const int32_t total : {0, -34, -35}) {
			Check("a total from -35 up is not touched", total, Total(unit, total) == total && Rate(Total(unit, total)) > 0);
		}
		for (const int32_t total : {-36, -54, -55, -59, -65, -100, -119, -120, -121, -400}) {
			Check("a total below -35 counts as -35", total, Total(unit, total) == -35 && Rate(Total(unit, total)) > 0);
		}
		constexpr int32_t Chill = -25;
		for (const int32_t own : {0, 10, 25, 60, -20}) {
			for (const int32_t curse : {0, -34, -35, -36, -54, -55, -59, -65, -100, -120}) {
				const int32_t chilledFirst = Total(unit, own + ChillCastAdd(Total(unit, own), Chill) + curse);
				Check("chill, then a curse", own + curse, chilledFirst >= -35 && Rate(chilledFirst) > 0);
				const int32_t chilledLast = Total(unit, own + curse + ChillCastAdd(Total(unit, own + curse), Chill));
				Check("a curse, then chill", own + curse, chilledLast >= -35 && Rate(chilledLast) > 0);
				// The limit must not change what chill takes: it decides on the sign, which the limit keeps
				Check("chill takes the same with the limit", own + curse,
				      ChillCastAdd(Total(unit, own + curse), Chill) == ChillCastAdd(own + curse, Chill));
			}
		}
	}
	for (const int32_t total : {30, 200}) {
		Check("a positive total is not touched", total, Bounded(total) == total);
	}
	for (int32_t total = -400; total < 400; ++total) {
		if (Rate(Bounded(total)) < Rate(Bounded(total - 1)) || Rate(Bounded(total)) <= 0) {
			Check("a lower total is never faster", total, false);
		}
	}

	g_accepts = false;
	Check("a refused rule is reported", 0, !InstallCastRateFloor(&Context, report, sizeof(report)) && std::string(report).find("FAILED") != std::string::npos);
	return g_failures == 0 ? 0 : 1;
}
