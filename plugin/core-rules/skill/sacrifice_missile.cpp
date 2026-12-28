// Whether a missile hit is an outer missile of Multiple Shot or Split Throw, for its hit effects (item/crushing_blow.cpp,
// OuterMissileHitEvents),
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

// The player skills whose outer missiles carry the no-procs flag (skill/split_throw.cpp); PD2's rule asks for the flag alone
// (PD2R#3777): Multiple Shot, Split Throw, Multiple Shot Proc
constexpr auto OuterSkill(int32_t skill) noexcept -> bool {
	return skill == 12 || skill == 447 || skill == 675;
}

struct Key {
	int32_t type = -1;  // -1: not read
	uint32_t id = 0;
	friend auto operator==(const Key&, const Key&) noexcept -> bool = default;
};

// All of it is read inside the collision event: a build that asked for the missile at the hit effects got none (#1573)
struct Impact {
	uint32_t row = 0;
	int32_t skill = -1;  // -1: no impact since the last hit
	Key owner, target;   // read for an outer missile only
};

const D2RL::UnitService* g_units = nullptr;  // null until the listener is in
std::atomic<bool> g_trace {false};           // `multiple-shot-trace on`, a test aid, off at start
thread_local Impact t_impact;

auto KeyOf(const Unit* unit) noexcept -> Key {
	return {d2r::At<int32_t>(unit, d2r::rva::UnitType), d2r::At<uint32_t>(unit, d2r::rva::UnitIdField)};
}

void ReadSkill(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* missile, void* out) noexcept {
	*static_cast<int32_t*>(out) = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::MissileSkill)(reinterpret_cast<Unit*>(missile));
}

void ReadKey(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* out) noexcept {
	*static_cast<Key*>(out) = KeyOf(reinterpret_cast<const Unit*>(unit));
}

void OnCollision(const D2RL::PluginContext* context, D2RL::Combat::MissileCollisionEvent* event, void*) noexcept {
	t_impact = {.row = event->missileId};
	(void)g_units->withNativeUnit(context, event->missile, ReadSkill, &t_impact.skill);
	if (OuterSkill(t_impact.skill)) {
		(void)g_units->withNativeUnit(context, event->owner, ReadKey, &t_impact.owner);
		(void)g_units->withNativeUnit(context, event->targetUnit, ReadKey, &t_impact.target);
	}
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
	g_units = units;
	const combat::MissileCollisionListener listener {
		.structSize = combat::MissileCollisionListenerSize, .priority = INT32_MIN, .callback = OnCollision};
	combat::ListenerHandle handle = combat::InvalidHandle;
	if (service->registerMissileCollisionListener(context, &listener, &handle) != combat::Result::Success) {
		g_units = nullptr;
		return "missile collision listener refused";
	}
	return nullptr;
}

}  // namespace

auto OuterMissileHit(const Unit* attacker, const Unit* target) noexcept -> bool {
	if (g_units == nullptr || attacker == nullptr || target == nullptr) {
		return false;
	}
	const Impact impact = t_impact;
	t_impact = {};  // one impact gives one hit
	const Key shooter = KeyOf(attacker), victim = KeyOf(target);
	const bool outer = OuterSkill(impact.skill);
	const bool own = outer && impact.owner == shooter && impact.target == victim;
	if (g_trace.load(std::memory_order_relaxed)) {
		const char* const what = own                               ? "an outer missile"
		                         : outer && impact.owner.type < 0  ? "an outer missile, owner read FAILED"
		                         : outer && impact.target.type < 0 ? "an outer missile, target read FAILED"
		                         : outer                           ? "an outer missile from another impact"
		                         : impact.skill >= 0               ? "another missile"
		                                                           : "no missile known";
		plog::Info("multiple-shot-trace: hit on unit %u by missile row %u of skill %d: %s", victim.id, impact.row, impact.skill, what);
	}
	return own;
}

auto InstallMultipleShotMissile(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Listen(context);
	if (why == nullptr) {
		plog::Info("multiple shot: missile of the hit on (missile collision listener)");
		if (!context->RegisterConsoleCommand("multiple-shot-trace", TraceCommand,
		                                     "`multiple-shot-trace on|off` (dev) logs whether each missile hit without on-hit effects is an outer missile of Multiple Shot or Split Throw.")) {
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
