// Cooldowns do not block a cast in town, except those of Werewolf, Werebear and Vampire Form (BRODIABLO/Diablo#2184,
// ProjectDiablo.dll `0x102fc290`). D2R's usable test and its red icon read the cooldown each side has set, so the rule sets
// none: CombatService asks the listener on the host and, for the client's own copy, on the client.
// PD2 sets the cooldown and ignores it in town; docs/deviations/08-engine-approximated-2.md has what that leaves different.
#include "common.h"
#include "registry.h"

#include "town_cooldown.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

namespace combat = D2RL::Combat;
namespace units = D2RL::Units;
namespace town = pd2::town_cooldown;

const D2RL::UnitService* g_units = nullptr;
std::atomic<uint32_t> g_logged {0};  // the host's and the client's threads both come here
constexpr uint32_t LogLimit = 8;     // a line costs a disk flush on the game thread

void SkillCooldown(const D2RL::PluginContext* context, combat::SkillCooldownEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < combat::SkillCooldownEventSize || event->frames <= 0) {
		return;
	}
	units::UnitInfo info {.structSize = units::UnitInfoSize};
	if (g_units->getUnitInfo(context, event->unit, &info) != units::Result::Success) {
		return;
	}
	const int32_t frames = event->frames;
	event->frames = town::Frames(event->skillId, (info.flags & units::UnitInTown) != 0, frames);
	if (event->frames != frames && g_logged.load() < LogLimit && g_logged++ < LogLimit) {
		plog::Info("town-cooldown: skill %u: %d frames dropped in level %u (%s)", event->skillId, frames, info.levelId,
		           (event->flags & combat::SkillEventClient) != 0 ? "client" : "host");
	}
}

// Null when the listener is in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd)) {
		return "no unit service";
	}
	const D2RL::CombatService* service = nullptr;
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(service, D2RL::CombatServiceRegisterSkillCooldownListenerFieldEnd)) {
		return "no skill cooldown service";
	}
	// Last in the chain: no other listener's frames count in town
	const combat::SkillCooldownListener listener {
	    .structSize = combat::SkillCooldownListenerSize, .priority = INT32_MIN, .callback = SkillCooldown};
	combat::ListenerHandle handle = combat::InvalidHandle;
	return service->registerSkillCooldownListener(context, &listener, &handle) == combat::Result::Success ? nullptr
	                                                                                                      : "listener refused";
}

}  // namespace

auto InstallTownCooldown(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Listen(context);
	if (why == nullptr) {
		plog::Info("town-cooldown: no cooldowns in town on (skill cooldown listener)");
	} else {
		plog::Error("town-cooldown: no cooldowns in town FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; town-cooldown: %s", why == nullptr ? "on" : "FAILED");
	}
	return why == nullptr;
}

PD2R_RULE(InstallTownCooldown, 10190)
