// Prevent Merc Death in Town (BRODIABLO/Diablo#1418): a tick in town leaves a hireling one life point, the same tick outside
// town keeps its amount, and no other unit's tick changes.
#include "../core-rules/skill/merc_town.cpp"

#include <cstdlib>
#include <cstring>
#include <string>

namespace {

namespace combat = D2RL::Combat;
namespace units = D2RL::Units;
using D2RL::Lifecycle::UnitType;

int g_failures = 0;
std::string g_log;
D2RL::CombatService g_combatService {};
D2RL::UnitService g_unitService {};
combat::LifeTickListener g_listener {};
units::UnitInfo g_unit {};
units::Result g_infoResult = units::Result::Success;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

auto Logged(const char* text) -> bool { return g_log.find(text) != std::string::npos; }

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Combat ? static_cast<const void*>(&g_combatService) : &g_unitService;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

// The life that a tick leaves
auto Tick(int32_t life, int32_t amount) -> int32_t {
	combat::LifeTickEvent event {.structSize = combat::LifeTickEventSize, .unit = 7, .amount = amount, .life = life, .lethal = amount >= life};
	g_listener.callback(&Context, &event, g_listener.userData);
	Check(event.action == combat::LifeTickAction::Native, "the tick is never skipped");
	return life - event.amount;
}

void Place(UnitType type, uint32_t classId, bool town) {
	g_unit = {.structSize = units::UnitInfoSize, .flags = town ? units::UnitInTown : 0};
	g_unit.identity.type = type;
	g_unit.identity.classId = classId;
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps the lines before it
	plog::Init(&Context, "core-rules");
	g_combatService.serviceVersion = D2RL::CombatService::AbiVersion;
	g_combatService.registerLifeTickListener = [](const D2RL::PluginContext*, const combat::LifeTickListener* listener, combat::ListenerHandle* handle) noexcept {
		g_listener = *listener;
		*handle = 1;
		return combat::Result::Success;
	};
	g_unitService.serviceSize = D2RL::UnitServiceSize;
	g_unitService.serviceVersion = D2RL::UnitService::AbiVersion;
	g_unitService.getUnitInfo = [](const D2RL::PluginContext*, D2RL::UnitHandle, units::UnitInfo* out) noexcept {
		*out = g_unit;
		return g_infoResult;
	};

	char report[256] = "";
	g_combatService.serviceSize = D2RL::CombatServiceRegisterLifeTickListenerFieldEnd - 8;
	Check(!InstallMercTown(&Context, report, sizeof(report)) && g_listener.callback == nullptr, "without the service the rule is off");
	Check(std::strstr(report, "FAILED (no life tick service)") != nullptr, "the report says why");
	g_combatService.serviceSize = D2RL::CombatServiceSize;
	Check(InstallMercTown(&Context, report, sizeof(report)) && Logged("merc town: protection on"), "the rule is on");
	Check(g_listener.structSize == combat::LifeTickListenerSize && g_listener.flags == 0 && g_listener.priority == INT32_MIN, "the listener runs last");

	for (const uint32_t classId : {271u, 338u, 359u, 560u, 561u, 1073u, 1322u}) {
		Place(UnitType::Monster, classId, true);
		Check(Tick(300, 410) == 256 && Tick(500, 300) == 256, "a hireling in town keeps one life point");
		Check(Tick(256, 410) == 256 && Tick(17, 246) == 17, "at one life point or less it loses nothing");
		Check(Tick(5000, 410) == 4590, "a tick that leaves more than one life point stays");
		Place(UnitType::Monster, classId, false);
		Check(Tick(300, 410) == -110, "the same tick outside town kills");
	}
	Check(Logged("town tick lowered classId=271 level=0 hp=300 amount=410 allowed=44"), "a lowered tick is logged");
	Check(Logged("lethal tick outside town left alone classId=271 level=0 hp=300 amount=410"), "a lethal tick outside town is logged");
	Place(UnitType::Monster, 19, true);
	Check(Tick(300, 410) == -110, "another monster in town keeps its tick");
	Place(UnitType::Player, 271, true);
	Check(Tick(300, 410) == -110, "a player keeps its tick");
	Place(UnitType::Monster, 271, true);
	g_infoResult = units::Result::NotFound;
	Check(Tick(300, 410) == -110, "a unit that cannot be read keeps its tick");

	std::printf("%s\n", g_failures == 0 ? "merc_town_check: ok" : "merc_town_check: FAILED");
	return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
