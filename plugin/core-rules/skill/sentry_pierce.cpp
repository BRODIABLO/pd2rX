// #3364: Assassin sentries keep mastery and target-side resistance rules, but not caster pierce.
#include "common.h"
#include "registry.h"
#include "log.h"
#include "resistance_rules.h"
#include "sentry_pierce.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/console.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

using d2r::Game;
using d2r::Unit;

// PD2R monstats rows (the compiled table skips Expansion), not classic PD2 IDs.
constexpr int32_t TrapWakeOfFire = 410;
constexpr int32_t TrapChargedBolt = 411;
constexpr int32_t TrapLightning = 412;
constexpr int32_t TrapWakeOfInferno = 415;
constexpr int32_t TrapDeath = 416;
constexpr int32_t TrapChainLightning = 759;

constexpr bool IsSentry(int32_t type, int32_t id) noexcept {
	return type == 1 && (id == TrapWakeOfFire || id == TrapChargedBolt || id == TrapLightning ||
	                     id == TrapWakeOfInferno || id == TrapDeath || id == TrapChainLightning);
}
constexpr bool IsElementalPierce(int32_t stat) noexcept { return stat >= 333 && stat <= 336; }
static_assert(IsSentry(1, 759) && !IsSentry(0, 759) && !IsSentry(1, 413));
static_assert(IsElementalPierce(333) && IsElementalPierce(336) &&
              !IsElementalPierce(332) && !IsElementalPierce(337));

// The attacker's pierce stat for each damage type (D2RCore 1.4.2's table at 0xad8170, the same for a hit's resistance and
// for getEffectiveResistance). Physical and magic pierce are no trap rule.
constexpr int32_t PierceStat(D2RL::Combat::DamageType type) noexcept {
	switch (type) {
		case D2RL::Combat::DamageType::Fire: return 333;
		case D2RL::Combat::DamageType::Lightning: return 334;
		case D2RL::Combat::DamageType::Cold: return 335;
		case D2RL::Combat::DamageType::Poison: return 336;
		default: return -1;
	}
}

constexpr const char* TypeName(D2RL::Combat::DamageType type) noexcept {
	constexpr const char* Names[] = {"physical", "fire", "lightning", "cold", "magic", "poison"};
	const auto index = static_cast<uint32_t>(type);
	return index < 6 ? Names[index] : "unknown";
}

const D2RL::CombatService* g_combat = nullptr;
const D2RL::UnitService* g_units = nullptr;
std::atomic<bool> g_trace {false};  // `sentry-trace on`, a test aid, off at start
std::atomic<bool> g_mismatchLogged {false};

// Who hits, read once for all damage types of a hit
struct Source {
	uint64_t hitId;
	D2RL::UnitHandle shooter;  // whose pierce the game uses: the attacker, or a missile's owner
	int32_t type, classId;     // the shooter's, or for a sentry the trap's
	bool sentry;
};
thread_local Source t_source {};

void ReadSource(const D2RL::PluginContext* context, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* nativeUnit, void* out) noexcept {
	auto* game = reinterpret_cast<Game*>(nativeGame);
	auto* unit = reinterpret_cast<Unit*>(nativeUnit);
	auto& source = *static_cast<Source*>(out);
	if (game == nullptr) {
		return;
	}
	const auto owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner);
	Unit* shooter = nullptr;
	// A child projectile may refer to its parent missile rather than directly to the trap.
	for (int depth = 0; unit != nullptr && depth < 4; ++depth) {
		source.type = d2r::At<int32_t>(unit, d2r::rva::UnitType);
		source.classId = d2r::At<int32_t>(unit, d2r::rva::UnitClassId);
		if (source.type != 3) {
			source.sentry = IsSentry(source.type, source.classId);
			shooter = shooter != nullptr ? shooter : unit;
			break;
		}
		// D2R's missile damage (0x462e40, 0x436e90) goes one step up, and keeps the missile when it has no owner
		unit = owner(game, unit);
		shooter = shooter != nullptr ? shooter : unit;
	}
	if (shooter != nullptr) {
		(void)g_units->handleFromNative(context, reinterpret_cast<const D2RL::Native::Unit*>(shooter), &source.shooter);
	}
}

// The hit's resistance step, once per damage type. The event names no pierce, so the loader is asked for the same attacker
// and target; its answer counts only when it gives this hit's own resistance. Then a sentry's hit gets the resistance
// without the pierce. Base damage (with mastery), flat reduction, absorb and the target's own resistance stay as they are.
void Mitigation(const D2RL::PluginContext* context, D2RL::Combat::MitigationEvent* event, void*) noexcept {
	namespace combat = D2RL::Combat;
	pd2::resist::t_unpierced = {};  // the last event's
	if (event == nullptr || event->structSize < combat::MitigationEventMinimumResistanceFieldEnd ||
	    !IsElementalPierce(PierceStat(event->type))) {
		return;
	}
	if (t_source.hitId != event->hit.hitId || event->hit.hitId == combat::NoHitId) {
		t_source = {.hitId = event->hit.hitId, .shooter = event->hit.attacker, .type = -1, .classId = -1};
		if (g_units->withNativeUnit(context, event->hit.attacker, ReadSource, &t_source) != D2RL::Units::Result::Success) {
			t_source.sentry = false;
		}
	}
	const Source& source = t_source;
	const bool trace = g_trace.load(std::memory_order_relaxed);
	if (!source.sentry && !trace) {
		return;
	}
	combat::ResistanceInfo info {.structSize = combat::ResistanceInfoSize};
	const auto asked = g_combat->getEffectiveResistance(context, source.shooter, event->hit.target, event->type, &info);
	const pd2::sentry::Hit hit {event->resistance, event->beforeFloor, info.resistance, info.maximum, info.pierce};
	if (asked != combat::Result::Success || !pd2::sentry::SameResistance(hit)) {
		if (source.sentry && !g_mismatchLogged.exchange(true, std::memory_order_relaxed)) {
			plog::Warn("sentry-pierce: a %s hit of trap %d keeps its pierce: the loader's answer (result %u, resistance %d) is not the "
			           "hit's (resistance %d, before floor %d); logged once",
			           TypeName(event->type), source.classId, static_cast<unsigned>(asked), info.resistance, event->resistance,
			           event->beforeFloor);
		}
		return;
	}
	const int32_t before = event->resistance;
	if (source.sentry) {
		event->resistance = pd2::sentry::WithoutPierce(hit);
		if (hit.pierce > 0) {  // resistance_rules.cpp halves it before the floor
			pd2::resist::t_unpierced = {.set = true, .beforeFloor = hit.beforeFloor + hit.pierce};
		}
	}
	if (trace) {
		plog::Info("sentry-pierce: %s hit from %s (unit type %d, class %d): attacker pierce %d -> %d, target resistance %d -> %d "
		           "(own %d%s), damage %d in 1/256",
		           TypeName(event->type), source.sentry ? "a sentry" : "no sentry", source.type, source.classId, info.pierce,
		           source.sentry ? 0 : info.pierce, before, event->resistance, info.baseResistance,
		           (event->flags & combat::MitigationImmune) != 0 ? ", immune" : "", event->baseDamage);
	}
}

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("sentry-trace: usage `sentry-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "sentry-trace: on" : "sentry-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// Null when the listener is in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	namespace combat = D2RL::Combat;
	if (d2r::sig::MissileOwner.state != sigscan::State::Ok) {
		return "missile owner signature";
	}
	if (context->QueryService(&g_combat) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceGetEffectiveResistanceFieldEnd)) {
		return "no mitigation service";
	}
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no native unit service";
	}
	// First in the chain: it compares the game's own resistance, before another listener changes it
	const combat::MitigationListener listener {.structSize = combat::MitigationListenerSize, .priority = INT32_MAX, .callback = Mitigation};
	combat::ListenerHandle handle = combat::InvalidHandle;
	return g_combat->registerMitigationListener(context, &listener, &handle) == combat::Result::Success ? nullptr
	                                                                                                  : "mitigation listener refused";
}

}  // namespace

auto InstallSentryPierce(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Listen(context);
	if (why == nullptr) {
		plog::Info("sentry-pierce: PD2 sentry resistance rules on (mitigation listener)");
		if (!context->RegisterConsoleCommand("sentry-trace", TraceCommand,
		                                     "`sentry-trace on|off` (dev) logs each elemental hit's attacker pierce and the resistance it meets.")) {
			plog::Warn("sentry-trace: the console command is not registered");
		}
	} else {
		plog::Error("sentry-pierce: PD2 sentry resistance rules FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; sentry pierce %s%s%s", why == nullptr ? "on" : "FAILED (",
		              why == nullptr ? "" : why, why == nullptr ? "" : ")");
	}
	return why == nullptr;
}

PD2R_RULE(InstallSentryPierce, 680)
