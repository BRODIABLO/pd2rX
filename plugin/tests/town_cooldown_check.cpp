// A skill gets no cooldown in town, except Werewolf, Werebear and Vampire Form (BRODIABLO/Diablo#2184), on the host and on
// the client. Outside town nothing changes.
#include "../core-rules/skill/town_cooldown.cpp"

#include <string>
#include <string_view>

namespace {

constexpr D2RL::UnitHandle InTown = 1, Outside = 2, Unknown = 3;
constexpr uint32_t BoneArmor = 68, Grizzly = 247;

int g_failures = 0;
std::string g_log;
combat::SkillCooldownListener g_listener {};
D2RL::CombatService g_combatService {.serviceSize = D2RL::CombatServiceSize, .serviceVersion = D2RL::CombatService::AbiVersion};
D2RL::UnitService g_unitService {.serviceSize = sizeof(D2RL::UnitService), .serviceVersion = D2RL::UnitService::AbiVersion};

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept { (g_log += line) += '\n'; }

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Combat ? static_cast<const void*>(&g_combatService) : &g_unitService;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

auto Register(const D2RL::PluginContext*, const combat::SkillCooldownListener* listener, combat::ListenerHandle*) noexcept
    -> combat::Result {
	g_listener = *listener;
	return combat::Result::Success;
}
auto UnitInfo(const D2RL::PluginContext*, D2RL::UnitHandle unit, units::UnitInfo* info) noexcept -> units::Result {
	if (unit != InTown && unit != Outside) {
		return units::Result::NotFound;
	}
	info->flags = units::UnitMoving | (unit == InTown ? units::UnitInTown : 0U);
	info->levelId = unit == InTown ? 1 : 2;
	return units::Result::Success;
}

// The frames the game then sets
auto Set(D2RL::UnitHandle unit, uint32_t skillId, int32_t frames, uint32_t flags = 0) -> int32_t {
	combat::SkillCooldownEvent event {.structSize = combat::SkillCooldownEventSize, .flags = flags, .unit = unit, .skillId = skillId,
	                                  .level = 1, .frames = frames};
	g_listener.callback(&Context, &event, g_listener.userData);
	return event.frames;
}

}  // namespace

auto main() -> int {
	plog::Init(&Context, "core-rules");
	g_combatService.registerSkillCooldownListener = Register;
	g_unitService.getUnitInfo = UnitInfo;

	char report[128] = "core-rules";
	Check(InstallTownCooldown(&Context, report, sizeof(report)) && g_listener.callback != nullptr, "the listener is registered");
	Check(std::string_view(report) == "core-rules; town-cooldown: on", "the load report names the rule");
	Check(g_listener.priority == INT32_MIN, "the listener runs last");

	Check(Set(InTown, BoneArmor, 50) == 0, "Bone Armor gets no cooldown in town on the host");
	Check(Set(InTown, BoneArmor, 50, combat::SkillEventClient) == 0, "Bone Armor gets no cooldown in town on the client");
	Check(Set(InTown, Grizzly, 50) == 0, "another skill gets none in town");
	Check(Set(InTown, combat::GlobalSkillCooldown, 25) == 0, "the shared cooldown is not set in town");
	Check(Set(InTown, 223, 18) == 18, "Werewolf keeps its cooldown in town");
	Check(Set(InTown, 228, 18) == 18, "Werebear keeps its cooldown in town");
	Check(Set(InTown, 460, 18, combat::SkillEventClient) == 18, "Vampire Form keeps its cooldown in town");
	Check(Set(Outside, BoneArmor, 50) == 50, "outside town the host's cooldown stays");
	Check(Set(Outside, BoneArmor, 50, combat::SkillEventClient) == 50, "outside town the client's cooldown stays");
	Check(Set(Outside, 223, 18) == 18, "outside town Werewolf's cooldown stays");
	Check(Set(Unknown, BoneArmor, 50) == 50, "a unit the loader cannot read keeps its cooldown");
	Check(g_log.find("town-cooldown: skill 68: 50 frames dropped in level 1 (client)") != std::string::npos, "a drop is logged");
	for (uint32_t i = 0; i < LogLimit; ++i) {
		(void)Set(InTown, BoneArmor, 50);
	}
	g_log.clear();
	Check(Set(InTown, BoneArmor, 50) == 0 && g_log.empty(), "past the cap the rule still works and logs nothing");
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
