// Half freeze duration: 2 or more points cannot be frozen or chilled (#1864, BRODIABLO/Diablo#1426).
// PD2 (ProjectDiablo.dll 0x10304db0, called at 1.13c D2Game +0xdc477) sets the hit's freeze and cold lengths to 0 for a
// target with item_halffreezeduration >= 2 and halves them for 1; D2R halves them for any nonzero value, so only the first
// case is left to add. A timed state listener (SDK 0.6.0) rejects the hit's chill and freeze on such a target, player or
// monster; nothing in the game is patched.
#include "shared.h"

#include "half_freeze.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

namespace {

namespace combat = D2RL::Combat;

const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
std::atomic<bool> g_rejectLogged {false}, g_unreadLogged {false};

void __cdecl OnTimedState(const D2RL::PluginContext* context, combat::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || (event->origin != combat::Origin::Chill && event->origin != combat::Origin::Freeze)) {
		return;
	}
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	int32_t points = 0;
	if (g_units->handleFromIdentity(context, &event->target, &unit) != D2RL::Units::Result::Success ||
	    g_stats->readStat(context, unit, pd2::halffreeze::StatHalfFreeze, 0, D2RL::Stats::ValueKind::Effective, &points) !=
	        D2RL::Stats::Result::Success) {
		if (!g_unreadLogged.exchange(true, std::memory_order_relaxed)) {
			plog::Warn("half freeze: the target's stat was not read, its chill is applied; logged once");
		}
		return;
	}
	if (!pd2::halffreeze::Rejects(event->origin, points)) {
		return;
	}
	event->action = combat::StateAction::Reject;
	if (!g_rejectLogged.exchange(true, std::memory_order_relaxed)) {
		plog::Info("half freeze: %d points, %s kept off unit type %u (class %u); logged once", points,
		           event->origin == combat::Origin::Freeze ? "freeze" : "chill", static_cast<unsigned>(event->target.type),
		           event->target.classId);
	}
}

// Null when the listener is in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	const D2RL::CombatService* service = nullptr;
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(service, D2RL::CombatServiceRequiredSize)) {
		return "no combat service";
	}
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceHandleFromIdentityFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceReadStatFieldEnd)) {
		return "no stat service";
	}
	const combat::TimedStateListener listener {.structSize = combat::TimedStateListenerSize,
	                                           .flags = combat::ListenerIncludeCold,
	                                           .stateId = combat::AnyState,
	                                           .callback = OnTimedState};
	combat::ListenerHandle handle = combat::InvalidHandle;
	return service->registerTimedStateListener(context, &listener, &handle) == combat::Result::Success
	           ? nullptr
	           : "timed state listener refused";
}

void InstallItemHalfFreeze(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	const char* why = Listen(context);
	if (why == nullptr) {
		plog::Info("half freeze: 2 or more points cannot be frozen on (timed state listener)");
	} else {
		plog::Error("half freeze: 2 or more points cannot be frozen FAILED (%s)", why);
	}
	rule(why == nullptr, "half freeze", " FAILED (no listener)");
}
PD2R_ITEM_RULE(InstallItemHalfFreeze, 160)

}  // namespace
