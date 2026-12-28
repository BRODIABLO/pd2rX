// Clay Golem's slow skips the prime evils (#3988). pd2rX: through the SDK's item effect listener, with the loader's side and the
// monstats read replaced by host probes.
#include "../core-rules/skill/clay_golem_slow.cpp"
#include "../core-rules/sdk_functions/item_effects.cpp"

#include <cstdlib>

namespace {
constexpr uint32_t PrimeEvilClass = 242, Zombie = 5, Unread = 9999;
D2RL::Combat::ItemEffectListener g_listener {};
D2RL::CombatService g_combat {.serviceSize = D2RL::CombatServiceSize, .serviceVersion = D2RL::CombatService::AbiVersion};

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Query(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = &g_combat;
	return D2RL::ServiceQueryResult::Success;
}
void Quiet(const D2RL::PluginContext*, const char*) noexcept {}
const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Quiet, .logWarn = Quiet, .logError = Quiet, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

// True when D2R's event function runs, so the striker is slowed
auto Slows(D2RL::Lifecycle::UnitType type, uint32_t classId, uint32_t handler = ClayGolemSlow) -> bool {
	D2RL::Combat::ItemEffectEvent event {.structSize = D2RL::Combat::ItemEffectEventSize, .handler = handler, .target = {type, 7, classId, 0}};
	g_listener.callback(&Context, &event, g_listener.userData);
	return event.action == D2RL::Combat::ItemEffectAction::Native;
}
}  // namespace

auto pd2::slow::PrimeEvil(const D2RL::PluginContext*, const D2RL::Lifecycle::UnitIdentity& monster) noexcept -> std::optional<bool> {
	return monster.classId == Unread ? std::nullopt : std::optional(monster.classId == PrimeEvilClass);
}

int main() {
	using D2RL::Lifecycle::UnitType;
	g_combat.registerItemEffectListener = [](const D2RL::PluginContext*, const D2RL::Combat::ItemEffectListener* listener, D2RL::Combat::ListenerHandle* handle) noexcept {
		g_listener = *listener;
		*handle = 1;
		return D2RL::Combat::Result::Success;
	};
	char report[128] = "";
	Check(InstallClayGolemSlow(&Context, report, sizeof(report)) && std::strstr(report, "FAILED") == nullptr, "the rule is on");
	Check(!Slows(UnitType::Monster, PrimeEvilClass), "a prime evil that strikes the golem is not slowed");
	Check(Slows(UnitType::Monster, Zombie), "any other monster is");
	Check(Slows(UnitType::Monster, Unread), "a monster whose monstats row is not read keeps D2R's rule");
	Check(Slows(UnitType::Player, PrimeEvilClass), "a player's class number is not read as a monster's");
	Check(Slows(UnitType::Monster, PrimeEvilClass, 26), "another event function still runs");
	return 0;
}
