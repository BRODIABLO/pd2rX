// Item slow, Slow Missiles and Decrepify do not touch the prime evils, and Life Tap not six map bosses, as in PD2 (#2004,
// #2219, BRODIABLO/Diablo#2186).
//
// Item slow: PD2's aura event 19 (item_slow; ProjectDiablo.dll 0x10346df0 PD2.gpr, 0x10346e00 installed, over 1.13c's in
// D2Game's event table +0x1077a8) returns 0 when the target is a monster for which D2Common #10278 is true (monstats
// `primeevil`), and on player vs player (not ported: PvP is cut), else runs vanilla.
// Slow Missiles: PD2's srvdo 6 (PD2.gpr 0x103ae7c0) callback 0x1036c920 rejects state 87 on the same monsters.
// Curses: PD2's state list creator (0x1036d840 installed) leaves before its curse gate for Decrepify (state 60, 0x1036d90b) on
// the same monsters, and for Life Tap (state 58, 0x1036d91e) on two sets of map boss classes.
//
// One timed state listener (SDK 0.6.0) rejects them before the game applies them (BRODIABLO/Diablo#1420); the target's
// `primeevil` cell comes from the loaded monstats table through the SDK too. Nothing in the game is patched.
#include "common.h"
#include "registry.h"
#include "slow_immunity.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/console.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/units.h>

#include <cstdio>
#include <string_view>

namespace {

namespace combat = D2RL::Combat;
namespace tables = D2RL::DataTables;

const D2RL::UnitService* g_units = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
std::atomic<bool> g_trace {false};  // `slow-trace on`, a test aid, off at start
std::atomic<bool> g_itemSlowLogged {false}, g_slowMissilesLogged {false}, g_decrepifyLogged {false}, g_lifeTapLogged {false}, g_unreadLogged {false};

}  // namespace

auto pd2::slow::PrimeEvil(const D2RL::PluginContext* context, const D2RL::Lifecycle::UnitIdentity& target) noexcept -> std::optional<bool> {
	if (g_units == nullptr || g_tables == nullptr) {
		return std::nullopt;
	}
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	tables::Bank bank {};
	tables::RowView row {.structSize = tables::RowViewSize};
	tables::ColumnInfo column {.structSize = tables::ColumnInfoSize};
	tables::ColumnValue value {.structSize = tables::ColumnValueSize, .type = tables::ColumnType::Bit};
	if (g_units->handleFromIdentity(context, &target, &unit) != D2RL::Units::Result::Success ||
	    g_tables->getUnitBank(context, unit, &bank) != tables::Result::Success ||
	    g_tables->getRow(context, bank, tables::TableId::MonStats, target.classId, &row) != tables::Result::Success ||
	    g_tables->getColumnInfo(context, tables::TableId::MonStats, "primeevil", &column) != tables::Result::Success ||
	    g_tables->readColumn(context, &row, &column, &value) != tables::Result::Success) {
		return std::nullopt;
	}
	return value.integer != 0;
}

namespace {

// A rule's name in the log and its "first refusal" flag
struct RuleLog {
	const char* name;
	std::atomic<bool>& seen;
};

auto LogOf(pd2::slow::Rule rule) noexcept -> RuleLog {
	using pd2::slow::Rule;
	return rule == Rule::ItemSlow       ? RuleLog {"item slow", g_itemSlowLogged}
	       : rule == Rule::SlowMissiles ? RuleLog {"Slow Missiles", g_slowMissilesLogged}
	       : rule == Rule::Decrepify    ? RuleLog {"Decrepify", g_decrepifyLogged}
	                                    : RuleLog {"Life Tap", g_lifeTapLogged};
}

void OnTimedState(const D2RL::PluginContext* context, combat::TimedStateEvent* event, void*) noexcept {
	using pd2::slow::Rule;
	if (event == nullptr) {
		return;
	}
	const Rule rule = pd2::slow::RuleFor(event->origin, event->stateId, event->target.type);
	if (rule == Rule::None) {
		return;
	}
	const bool byClass = rule == Rule::LifeTap;
	const RuleLog log = LogOf(rule);
	const auto immune = byClass ? std::optional<bool>(pd2::slow::LifeTapImmune(event->target.classId))
	                            : pd2::slow::PrimeEvil(context, event->target);
	if (!immune.has_value()) {
		if (!g_unreadLogged.exchange(true, std::memory_order_relaxed)) {
			plog::Warn("slow: monstats row %u not read, %s is applied; logged once", event->target.classId, log.name);
		}
		return;
	}
	const char* kind = byClass ? "map boss" : "prime evil";
	if (*immune) {
		event->action = combat::StateAction::Reject;
		LogFirst(log.seen, "slow: %s kept off %s %u; logged once", log.name, kind, event->target.classId);
	}
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("slow-trace: %s, state %u, origin %u, monster %u (unit %u), %s %d: %s", log.name, event->stateId,
		           static_cast<unsigned>(event->origin), event->target.classId, event->target.id, kind, *immune ? 1 : 0,
		           *immune ? "rejected" : "applied");
	}
}

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("slow-trace: usage `slow-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "slow-trace: on" : "slow-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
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
	if (context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceReadColumnFieldEnd)) {
		return "no data table service";
	}
	// Every state: item slow is told by its origin, the others by their state
	const combat::TimedStateListener listener {.structSize = combat::TimedStateListenerSize, .stateId = combat::AnyState, .callback = OnTimedState};
	combat::ListenerHandle handle = combat::InvalidHandle;
	return service->registerTimedStateListener(context, &listener, &handle) == combat::Result::Success ? nullptr
	                                                                                                   : "timed state listener refused";
}

}  // namespace

auto InstallSlowPrimeEvil(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Listen(context);
	if (why == nullptr) {
		plog::Info("slow: item slow and Slow Missiles skip prime evils on (timed state listener)");
		if (!context->RegisterConsoleCommand("slow-trace", TraceCommand,
		                                     "`slow-trace on|off` (dev) logs each item slow, Slow Missiles, Decrepify and Life Tap on a monster and whether it is kept off.")) {
			plog::Warn("slow-trace: the console command is not registered");
		}
	} else {
		plog::Error("slow: item slow and Slow Missiles skip prime evils FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; slow: skip prime evils %s%s%s", why == nullptr ? "on" : "FAILED (",
		              why == nullptr ? "" : why, why == nullptr ? "" : ")");
	}
	return why == nullptr;
}

PD2R_RULE(InstallSlowPrimeEvil, 430)
