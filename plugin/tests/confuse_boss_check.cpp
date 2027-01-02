// Confuse against bosses (BRODIABLO/Diablo#2400): the state is rejected where D2R's own AI test or its hostility test says no,
// it lands everywhere else, and no other curse is heard. The two tests are stand-ins; their signature is checked on a copy of
// the callback's bytes.
#include "../core-rules/skill/confuse_boss.cpp"

#include <cstdlib>
#include <string>

namespace {

using combat::StateAction;

constexpr uint32_t Zombie = 5, Griswold = 365, Skeleton = 363;
constexpr uint32_t AmplifyDamage = 9, DimVision = 23, Terror = 56, Attract = 57, SigilRancor = 193;
int g_failures = 0, g_asked = 0;
bool g_allChecks = true;
std::string g_log;
D2RL::CombatService g_combatService {};
combat::TimedStateListener g_listener {};
uint8_t g_game[8], g_caster[8], g_bossUnit[8], g_plainUnit[8], g_petUnit[8];

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

auto Count(const std::string& text) -> int {
	int count = 0;
	for (size_t at = g_log.find(text); at != std::string::npos; at = g_log.find(text, at + 1)) {
		++count;
	}
	return count;
}

auto Query(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = &g_combatService;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

// D2R's two tests: the pet is the caster's own, the boss may not change its AI
auto Hostile(d2r::Game* game, d2r::Unit* caster, d2r::Unit* target) noexcept -> int32_t {
	g_allChecks = g_allChecks && reinterpret_cast<uint8_t*>(game) == g_game && reinterpret_cast<uint8_t*>(caster) == g_caster;
	return reinterpret_cast<uint8_t*>(target) != g_petUnit ? 1 : 0;
}
auto AiTest(d2r::Unit* target, bool state143, bool unique, bool boss, bool switchAi) noexcept -> bool {
	++g_asked;
	g_allChecks = g_allChecks && state143 && unique && boss && switchAi;
	return reinterpret_cast<uint8_t*>(target) != g_bossUnit;
}

auto Apply(uint32_t state, uint8_t* unit, uint32_t classId, bool source = true) -> StateAction {
	combat::TimedStateEvent event {.structSize = combat::TimedStateEventSize, .stateId = state,
	                               .target = {D2RL::Lifecycle::UnitType::Monster, 7, classId, 0}};
	event.game = reinterpret_cast<decltype(event.game)>(g_game);
	event.sourceUnit = source ? reinterpret_cast<decltype(event.sourceUnit)>(g_caster) : nullptr;
	event.targetUnit = reinterpret_cast<decltype(event.targetUnit)>(unit);
	event.skillId = 81;
	event.level = 20;
	event.duration = 500;
	g_listener.callback(&Context, &event, g_listener.userData);
	Check(event.duration == 500 && event.level == 20, "the curse keeps its level and duration");
	return event.action;
}

}  // namespace

int main() {
	plog::Init(&Context, "core-rules");
	g_combatService.serviceVersion = D2RL::CombatService::AbiVersion;
	g_combatService.serviceSize = D2RL::CombatServiceSize;
	g_combatService.registerTimedStateListener = [](const D2RL::PluginContext*, const combat::TimedStateListener* listener, combat::ListenerHandle* handle) noexcept {
		g_listener = *listener;
		*handle = 1;
		return combat::Result::Success;
	};

	char report[256] = "";
	Check(!InstallConfuseBoss(&Context, report, sizeof(report)) && g_listener.callback == nullptr, "without D2R's tests the rule is off");
	Check(std::strstr(report, "confuse: bosses refuse it FAILED (signature differs)") != nullptr, "the report says why");

	alignas(8) uint8_t call[] = {0xe8, 0x10, 0, 0, 0, 0xe8, 0xf6, 0xff, 0xff, 0xff};
	const auto at = reinterpret_cast<uint64_t>(call);
	Check(CallTarget(at) == at + 0x15 && CallTarget(at + 5) == at, "a call's target is read forward and backward");

	g_hostile = Hostile;
	g_aiTest = AiTest;
	g_combatService.serviceSize = D2RL::CombatServiceRequiredSize - 8;
	Check(Listen(&Context) != nullptr && g_listener.callback == nullptr, "an older combat service is refused");
	g_combatService.serviceSize = D2RL::CombatServiceSize;
	Check(Listen(&Context) == nullptr && g_listener.callback != nullptr, "the listener is in");
	Check(g_listener.stateId == ConfuseState && g_listener.flags == 0, "it hears Confuse's state alone");

	Check(Apply(ConfuseState, g_bossUnit, Griswold) == StateAction::Reject, "Confuse is kept off a boss");
	Check(Apply(ConfuseState, g_plainUnit, Zombie) == StateAction::Native, "Confuse lands on another monster");
	Check(Apply(ConfuseState, g_petUnit, Skeleton) == StateAction::Reject, "Confuse is kept off the caster's own summon");
	Check(Apply(ConfuseState, g_bossUnit, Griswold, false) == StateAction::Reject &&
	          Apply(ConfuseState, g_plainUnit, Zombie, false) == StateAction::Native,
	      "without a caster the AI test alone decides");
	Check(g_allChecks, "D2R's tests get the game, the caster and all four switches, as from its callback");
	Check(Count("confuse: kept off monster 365 (its AI may not change)") == 1 && Count("confuse: kept off") == 1,
	      "the first refusal is logged once");
	Check(Count("confuse-trace") == 0, "the trace is off at start");

	g_asked = 0;
	bool others = true;
	for (const uint32_t state : {AmplifyDamage, DimVision, Terror, Attract, SigilRancor}) {
		others = Apply(state, g_bossUnit, Griswold) == StateAction::Native && others;
	}
	Check(others && g_asked == 0, "the other curses and Sigil Rancor are left to D2R");

	g_trace = true;
	Apply(ConfuseState, g_bossUnit, Griswold);
	Apply(ConfuseState, g_plainUnit, Zombie);
	Apply(ConfuseState, g_petUnit, Skeleton);
	Check(Count("confuse-trace: skill 81, level 20, monster 365 (unit 7), hostile 1: rejected") == 1 &&
	          Count("confuse-trace: skill 81, level 20, monster 5 (unit 7), hostile 1: applied") == 1 &&
	          Count("confuse-trace: skill 81, level 20, monster 363 (unit 7), hostile 0: rejected") == 1,
	      "the trace names the monster and the outcome");
	return g_failures == 0 ? 0 : 1;
}
