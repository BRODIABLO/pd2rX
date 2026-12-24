// Whether a missile hit is an arrow of Multiple Shot, for its hit effects (item/crushing_blow.cpp, MultipleShotHitEvents),
// which get only the shooter.
//
// D2RLoader's collision event names the missile, its owner and its target just before the hit effects of that impact
// (BRODIABLO/Diablo#1573). It comes for each impact, also for a missile that always hits, so the last one is this hit's
// and a missed or blocked arrow's record never outlives the next impact. The roll events do not fit: a missile that
// always hits has no to-hit roll and would take a missed arrow's, and a hit without physical damage has no block roll.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "pd2_engine.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/console.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

using d2r::Unit;

constexpr int32_t MultipleShotSkill = 12;

struct Impact {
	D2RL::UnitHandle missile, owner, target;
	uint32_t row;
};

const D2RL::PluginContext* g_context = nullptr;
const D2RL::UnitService* g_units = nullptr;  // null until the listener is in
std::atomic<bool> g_trace {false};           // `multiple-shot-trace on`, a test aid, off at start
thread_local Impact t_impact {D2RL::InvalidUnitHandle, D2RL::InvalidUnitHandle, D2RL::InvalidUnitHandle, 0};

void OnCollision(const D2RL::PluginContext*, D2RL::Combat::MissileCollisionEvent* event, void*) noexcept {
	t_impact = {event->missile, event->owner, event->targetUnit, event->missileId};
}

void ReadSkill(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* missile, void* out) noexcept {
	*static_cast<int32_t*>(out) = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::rva::MissileSkill)(reinterpret_cast<Unit*>(missile));
}

auto Handle(const Unit* unit) noexcept -> D2RL::UnitHandle {
	D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
	const auto result = g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(unit), &handle);
	return result == D2RL::Units::Result::Success ? handle : D2RL::InvalidUnitHandle;
}

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("multiple-shot-trace: usage `multiple-shot-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "multiple-shot-trace: on" : "multiple-shot-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// Null when the listener is in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	namespace combat = D2RL::Combat;
	const D2RL::CombatService* service = nullptr;
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(service, D2RL::CombatServiceRegisterMissileCollisionListenerFieldEnd)) {
		return "no missile collision service";
	}
	const D2RL::UnitService* units = nullptr;
	if (context->QueryService(&units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no native unit service";
	}
	// Last in the chain: a collision that another listener skips never hits
	const combat::MissileCollisionListener listener {
		.structSize = combat::MissileCollisionListenerSize, .priority = INT32_MIN, .callback = OnCollision};
	combat::ListenerHandle handle = combat::InvalidHandle;
	if (service->registerMissileCollisionListener(context, &listener, &handle) != combat::Result::Success) {
		return "missile collision listener refused";
	}
	g_context = context;
	g_units = units;
	return nullptr;
}

}  // namespace

auto MultipleShotHit(const Unit* attacker, const Unit* target) noexcept -> bool {
	if (g_units == nullptr || attacker == nullptr || target == nullptr) {
		return false;
	}
	const Impact impact = t_impact;
	t_impact.missile = D2RL::InvalidUnitHandle;  // one impact gives one hit
	int32_t skill = -1;
	const bool known = impact.missile != D2RL::InvalidUnitHandle && impact.owner == Handle(attacker) &&
	                   impact.target == Handle(target) &&
	                   g_units->withNativeUnit(g_context, impact.missile, ReadSkill, &skill) == D2RL::Units::Result::Success;
	const bool arrow = known && skill == MultipleShotSkill;
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("multiple-shot-trace: hit on unit %u by missile row %u of skill %d: %s", static_cast<uint32_t>(Handle(target)),
		           known ? impact.row : 0, skill, arrow ? "an arrow of Multiple Shot" : known ? "another missile" : "no missile known");
	}
	return arrow;
}

auto InstallMultipleShotMissile(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Listen(context);
	if (why == nullptr) {
		plog::Info("multiple shot: missile of the hit on (missile collision listener)");
		if (!context->RegisterConsoleCommand("multiple-shot-trace", TraceCommand,
		                                     "`multiple-shot-trace on|off` (dev) logs whether each missile hit without on-hit effects is Multiple Shot's.")) {
			plog::Warn("multiple-shot-trace: the console command is not registered");
		}
	} else {
		plog::Error("multiple shot: missile of the hit FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; multiple shot missile%s%s%s", why == nullptr ? "" : " FAILED (",
		              why == nullptr ? "" : why, why == nullptr ? "" : ")");
	}
	return why == nullptr;
}

PD2R_RULE(InstallMultipleShotMissile, 210)
