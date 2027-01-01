// PD2's resistance limits (BRODIABLO/Diablo#2178): a maximum of 90 for players and mercenaries, half of a monster's
// resistance below 0 against a player and what they own, and at most 90 for a player's summon. The rules and the addresses
// on both sides are in common/resistance_rules.h.
//
// PluginSDK services, and nothing in the game is patched; only a unit's owner is read natively (common/kill_owner.h):
//   - a stat rule holds each maximum resistance stat at 15 when the game computes it, so every reader gets 75 + 15;
//   - the mitigation listener sets a hit's resistance;
//   - the timed state listener corrects the poison, cold and freeze length, which have no mitigation event. Against a
//     length resistance of 100 the game has no state to apply, so a summon that is immune keeps no effect. A mercenary's
//     lengths are left alone: both games take the difficulty penalty off, then stop at 75 for poison, which has no maximum
//     stat (PD2's row with stat 110 at D2Game.dll 0x102be8, D2RCore 1.4.2 0x477243). The stat rule already holds cold and
//     freeze at 90.
// A hit on a player is left alone: only PvP gives one a player as its attacker, and PvP is cut (docs/deviations/01-features-cut.md).
#include "common.h"
#include "registry.h"
#include "kill_owner.h"
#include "log.h"
#include "resistance_rules.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/console.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string_view>

namespace {

namespace combat = D2RL::Combat;
using D2RL::Lifecycle::UnitType;

// itemstatcost.txt: maxmagicresist, maxfireresist, maxlightresist, maxcoldresist, maxpoisonresist. Physical has its own 50.
constexpr uint32_t MaximumStats[] = {38, 40, 42, 44, 46};
constexpr uint32_t PoisonLengthResist = 110;  // item_poisonlengthresist, the poison length's own resistance

const D2RL::CombatService* g_combat = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
std::atomic<bool> g_trace {false};  // `resist-trace on`, a test aid, off at start
std::atomic<bool> g_unreadLogged {false};
std::atomic<bool> g_refusedLogged {false};

void Unread(const char* what) noexcept {
	if (!g_unreadLogged.exchange(true, std::memory_order_relaxed)) {
		plog::Warn("resistance: %s not read, the game's own resistance stays; logged once", what);
	}
}

void __cdecl LimitMaximum(const D2RL::PluginContext*, D2RL::Stats::StatRuleEvent* event, void*) noexcept {
	event->value = pd2::resist::MaximumStat(event->value);
}

struct OwnerQuestion {
	D2RL::Lifecycle::UnitIdentity unit;
	bool playerOwned;
};

// Only the game is used: the unit that led here can be another unit of the same hit
void __cdecl ReadPlayerOwned(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit*, void* out) noexcept {
	auto& question = *static_cast<OwnerQuestion*>(out);
	question.playerOwned = pd2::lan::PlayerOwner(reinterpret_cast<d2r::Game*>(game), question.unit) != nullptr;
}

// Whether the unit is a player, or a missile, summon or mercenary of one: PD2's owner rule (0x10374a60), at most two steps.
// Native, because UnitInfo::owner names no player for a mercenary or a summon (D2RLoader/D2RLoader#272). withNativeUnit
// refuses a mercenary that kept the game's hidden flag 0x100 (D2RLoader/D2RLoader#281), and the game's own lookup does not.
// So any unit of the hit may give the game, and the game finds `unit` in it.
auto PlayerOwned(const D2RL::PluginContext* context, D2RL::UnitHandle unit, std::initializer_list<D2RL::UnitHandle> others) noexcept -> bool {
	if (unit == D2RL::InvalidUnitHandle) {
		return false;
	}
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	if (g_units->getUnitInfo(context, unit, &info) != D2RL::Units::Result::Success) {
		Unread("a unit");
		return false;
	}
	OwnerQuestion question {.unit = info.identity, .playerOwned = false};
	const auto direct = g_units->withNativeUnit(context, unit, ReadPlayerOwned, &question);
	if (direct == D2RL::Units::Result::Success) {
		return question.playerOwned;
	}
	if (!g_refusedLogged.exchange(true, std::memory_order_relaxed)) {
		plog::Info("resistance: withNativeUnit refuses %s %u with result %u, its owner is read through the hit's other units; logged once",
		           info.identity.type == UnitType::Player ? "player" : info.identity.type == UnitType::Monster ? "monster" : "missile",
		           info.identity.id, static_cast<unsigned>(direct));
	}
	for (const D2RL::UnitHandle other : others) {
		if (other != D2RL::InvalidUnitHandle &&
		    g_units->withNativeUnit(context, other, ReadPlayerOwned, &question) == D2RL::Units::Result::Success) {
			return question.playerOwned;
		}
	}
	Unread("a unit's owner");
	return false;
}

auto IsMonster(const D2RL::PluginContext* context, D2RL::UnitHandle unit) noexcept -> bool {
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	return g_units->getUnitInfo(context, unit, &info) == D2RL::Units::Result::Success && info.identity.type == UnitType::Monster;
}

void __cdecl Mitigation(const D2RL::PluginContext* context, combat::MitigationEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < combat::MitigationEventMinimumResistanceFieldEnd ||
	    (event->resistance >= 0 && event->resistance <= pd2::resist::HighestMaximum) || !IsMonster(context, event->hit.target)) {
		return;
	}
	const int32_t before = pd2::resist::BeforeFloor(
	    event->resistance, pd2::resist::t_unpierced.set ? pd2::resist::t_unpierced.beforeFloor : event->beforeFloor);
	const bool byPlayer = before < 0 && PlayerOwned(context, event->hit.attacker, {event->hit.target, event->hit.source});
	const bool summon = before > 0 && PlayerOwned(context, event->hit.target, {event->hit.attacker, event->hit.source});
	const int32_t stock = event->resistance;
	event->resistance = pd2::resist::Monster(before, byPlayer, summon);
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("resist-trace: hit, type %u, before the floor %d, resistance %d -> %d%s", static_cast<unsigned>(event->type), before,
		           stock, event->resistance, (event->flags & combat::MitigationImmune) != 0 ? ", immune" : "");
	}
}

// The resistance that the game used for a length on a monster, before the floor; false when the loader does not say.
// `mercenary` is set instead for a mercenary, whose penalty and maximum are not in it.
auto LengthResistance(const D2RL::PluginContext* context, D2RL::UnitHandle source, D2RL::UnitHandle target, bool poison,
                      int32_t& resistance, bool& mercenary) noexcept -> bool {
	combat::ResistanceInfo info {.structSize = combat::ResistanceInfoSize};
	if (g_combat->getEffectiveResistance(context, source, target, poison ? combat::DamageType::Poison : combat::DamageType::Cold,
	                                     &info) != combat::Result::Success) {
		return false;
	}
	mercenary = info.maximum < 100;  // the SDK gives 100 for every other monster
	if (mercenary) {
		return true;
	}
	if (!poison) {
		resistance = pd2::resist::BeforeFloor(info.resistance, info.baseResistance - info.pierce);
		return true;
	}
	int32_t own = 0;
	if (g_stats->readStat(context, target, PoisonLengthResist, 0, D2RL::Stats::ValueKind::Effective, &own) !=
	    D2RL::Stats::Result::Success) {
		return false;
	}
	resistance = own >= 100 ? own : own - info.pierce;
	return true;
}

void __cdecl TimedState(const D2RL::PluginContext* context, combat::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || !combat::HasTimedStateEventField(event, combat::TimedStateEventRootOwnerFieldEnd)) {
		return;
	}
	const bool poison = event->origin == combat::Origin::Poison;
	if ((!poison && event->origin != combat::Origin::Chill && event->origin != combat::Origin::Freeze) ||
	    event->target.type != UnitType::Monster || event->source.type == UnitType::Invalid) {
		return;
	}
	D2RL::UnitHandle source = D2RL::InvalidUnitHandle, target = D2RL::InvalidUnitHandle;
	int32_t before = 0;
	bool mercenary = false;
	if (g_units->handleFromIdentity(context, &event->source, &source) != D2RL::Units::Result::Success ||
	    g_units->handleFromIdentity(context, &event->target, &target) != D2RL::Units::Result::Success ||
	    !LengthResistance(context, source, target, poison, before, mercenary)) {
		Unread("the resistance of a length");
		return;
	}
	if (mercenary) {
		if (g_trace.load(std::memory_order_relaxed)) {
			plog::Info("resist-trace: %s length on a mercenary, %d frames, left alone",
			           poison ? "poison" : event->origin == combat::Origin::Freeze ? "freeze" : "cold", event->duration);
		}
		return;
	}
	const bool byPlayer = before < 0 && event->sourceRootOwner.type == UnitType::Player;
	const bool summon = before > pd2::resist::HighestMaximum && PlayerOwned(context, target, {source});
	const int32_t from = std::max(before, pd2::resist::Floor), to = pd2::resist::Monster(before, byPlayer, summon);
	const int32_t stock = event->duration;
	event->duration = pd2::resist::Length(stock, from, to);
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("resist-trace: %s length, resistance %d -> %d, %d -> %d frames",
		           poison ? "poison" : event->origin == combat::Origin::Freeze ? "freeze" : "cold", from, to, stock, event->duration);
	}
}

auto __cdecl TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("resist-trace: usage `resist-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "resist-trace: on" : "resist-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// Null when every part is in, else what is missing
auto Register(const D2RL::PluginContext* context) noexcept -> const char* {
	if (context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceReadStatFieldEnd)) {
		return "no stat service";
	}
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceHandleFromIdentityFieldEnd) ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd) ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no unit service";
	}
	if (d2r::sig::FindUnit.state != sigscan::State::Ok || d2r::sig::MissileOwner.state != sigscan::State::Ok) {
		return "unit owner signatures";
	}
	if (context->QueryService(&g_combat) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceGetEffectiveResistanceFieldEnd)) {
		return "no combat service";
	}
	for (const uint32_t stat : MaximumStats) {
		D2RL::Stats::StatRule rule {};
		rule.structSize = D2RL::Stats::StatRuleSize;
		rule.priority = -1000;  // after any other rule for this stat
		rule.statId = stat;
		rule.unitMask = D2RL::Stats::RulePlayers | D2RL::Stats::RuleMonsters;
		rule.callback = &LimitMaximum;
		D2RL::Stats::RuleHandle handle {};
		if (g_stats->registerStatRule(context, &rule, &handle) != D2RL::Stats::Result::Success) {
			return "stat rule refused";
		}
	}
	// After sentry_pierce.cpp, which takes a trap's pierce out of the resistance first
	const combat::MitigationListener mitigation {.structSize = combat::MitigationListenerSize, .priority = -1000, .callback = Mitigation};
	combat::ListenerHandle handle = combat::InvalidHandle;
	if (g_combat->registerMitigationListener(context, &mitigation, &handle) != combat::Result::Success) {
		return "mitigation listener refused";
	}
	// First in its chain: it needs the length as the game worked it out
	const combat::TimedStateListener state {.structSize = combat::TimedStateListenerSize,
	                                        .flags = combat::ListenerIncludeCold,
	                                        .priority = INT32_MAX,
	                                        .stateId = combat::AnyState,
	                                        .callback = TimedState};
	return g_combat->registerTimedStateListener(context, &state, &handle) == combat::Result::Success ? nullptr
	                                                                                                 : "timed state listener refused";
}

}  // namespace

auto InstallResistanceRules(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Register(context);
	char line[128];
	std::snprintf(line, sizeof(line), "resistance: PD2's maximum of %d and half below 0 %s%s%s", pd2::resist::HighestMaximum,
	              why == nullptr ? "on" : "FAILED (", why == nullptr ? "" : why, why == nullptr ? "" : ")");
	if (why == nullptr) {
		plog::Info("%s", line);
		if (!context->RegisterConsoleCommand("resist-trace", TraceCommand,
		                                     "`resist-trace on|off` (dev) logs each resistance and length that PD2's limits look at.")) {
			plog::Warn("resist-trace: the console command is not registered");
		}
	} else {
		plog::Error("%s", line);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; %s", line);
	}
	return why == nullptr;
}

PD2R_RULE(InstallResistanceRules, 10210)
