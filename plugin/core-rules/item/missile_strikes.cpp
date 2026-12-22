// PD2's critical and deadly strike for missiles (IR3, docs/research/items/ir3-combat-stats.md), and the strike trace.
// D2RLoader 1.4.2 replaced D2R's missile roll (BRODIABLO/Diablo#1408): the old body is int3, so a hook there is refused
// and PD2's roll wraps the loader's function instead. The SDK's HitRollEvent cannot carry PD2's rule: it does not say
// which roll succeeded, does not name the weapon the mastery is read from, and sends no deadly strike event at chance 0.
#include "shared.h"

namespace itemrules {

// D2R rolls once when it makes a missile, so Multiple Shot rolls once per arrow (#1609), and stores a success as the
// missile's StatDeadlyStrike. Its hit then doubles physical once, as in PD2, whose live missile fill (0x102fe730) rolls
// the same way and whose multiplier for missiles (0x103045a0) nothing calls.
namespace {

std::atomic<bool> g_strikeTrace {false};      // `strike-trace on`, a test aid, off at start
std::atomic<bool> g_traceListening {false};
constexpr uint32_t StatMinDamage = 21, StatMaxDamage = 22, StatDamagePercent = 25;
constexpr uint32_t MissileRollRevision = 1;  // the replacement this wrap was checked against (SDK 1.4.2-beta function list)

auto Tracing() noexcept -> bool {
	return g_strikeTrace.load(std::memory_order_relaxed);
}

void TraceRoll(const char* what, Unit* unit, Unit* weapon, const Strike& s, const char* damage) noexcept {
	static constexpr const char* Kinds[] = {"none", "critical", "deadly"};
	using namespace d2r::rva;
	plog::Info("strike trace: %s roll, unit type %d id %u, weapon id %d class %d: crit %d roll %d, deadly %d (cap %d) roll %d: %s%s",
	           what, At<int32_t>(unit, UnitType), At<uint32_t>(unit, UnitIdField),
	           weapon != nullptr ? At<int32_t>(weapon, UnitIdField) : -1, weapon != nullptr ? At<int32_t>(weapon, UnitClassId) : -1,
	           s.critChance, s.critRoll, s.dsChance, s.dsCap, s.dsRoll, Kinds[s.kind], damage);
}

// A missile's physical part before its strike is rolled in its own minimum to maximum plus its damage percent, so the
// damage D2R built must sit in that range times 1, or times 2 with a strike.
auto InRange(int64_t built, int64_t low, int64_t high, int32_t percent, int32_t factor) noexcept -> bool {
	const auto raised = [&](int64_t v) { return (v + v * std::max(percent, -90) / 100) * factor; };
	return built >= raised(std::min(low, high)) && built <= raised(std::max(low, high));
}

// One line per hit's physical part, before resistance
void __cdecl TraceHit(const D2RL::PluginContext*, D2RL::Combat::DamageEvent* event, void*) noexcept {
	if (!Tracing() || event == nullptr || event->type != D2RL::Combat::DamageType::Physical || event->attackerUnit == nullptr ||
	    event->targetUnit == nullptr) {
		return;
	}
	using namespace d2r::rva;
	auto* unit = reinterpret_cast<Unit*>(event->attackerUnit);
	const uint32_t target = At<uint32_t>(reinterpret_cast<Unit*>(event->targetUnit), UnitIdField);
	const unsigned long long hit = D2RL::Combat::HasDamageEventField(event, D2RL::Combat::DamageEventHitIdFieldEnd) ? event->hitId : 0;
	if (At<int32_t>(unit, UnitType) != 3) {
		plog::Info("strike trace: hit %llu, unit type %d id %u on unit id %u: physical %d", hit, At<int32_t>(unit, UnitType),
		           At<uint32_t>(unit, UnitIdField), target, event->baseDamage);
		return;
	}
	const int32_t factor = Stat(unit, StatDeadlyStrike) != 0 ? 2 : 1;
	const int32_t low = Stat(unit, StatMinDamage), high = Stat(unit, StatMaxDamage), percent = Stat(unit, StatDamagePercent);
	plog::Info("strike trace: hit %llu, missile class %d id %u on unit id %u: physical %d to %d +%d%%, x%d -> %d: %s", hit,
	           At<int32_t>(unit, UnitClassId), At<uint32_t>(unit, UnitIdField), target, low, high, percent, factor, event->baseDamage,
	           InRange(event->baseDamage, low, high, percent, factor) ? "in range" : "OUT OF RANGE");
}

// The listener is only registered once the trace is asked for, so a normal game never runs it.
auto SetStrikeTrace(const D2RL::PluginContext* context, bool on) noexcept -> bool {
	if (on && !g_traceListening.load()) {
		const D2RL::CombatService* combat = nullptr;
		const D2RL::Combat::DamageListener listener {.structSize = D2RL::Combat::DamageListenerSize, .callback = TraceHit};
		D2RL::Combat::ListenerHandle handle {};
		if (context->QueryService(&combat) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasCombatServiceField(combat, D2RL::CombatServiceRequiredSize) ||
		    combat->registerDamageListener(context, &listener, &handle) != D2RL::Combat::Result::Success) {
			return false;
		}
		g_traceListening.store(true);
	}
	g_strikeTrace.store(on, std::memory_order_relaxed);
	return true;
}

auto StrikeTraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("strike-trace: usage `strike-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	if (!SetStrikeTrace(command->plugin, args == "on")) {
		command->plugin->WriteConsoleMessage("strike-trace: off (no combat service)");
		return D2RL::ConsoleCommandResult::Failed;
	}
	command->plugin->WriteConsoleMessage(args == "on" ? "strike-trace: on" : "strike-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// The wrapper never continues to the loader's roll, so D2R's three rolls do not run on top of PD2's. MissileCritRoll is
// the toolkit's address for the one game image the plugins accept (ADR 0004): a replaced function has no bytes to sign.
auto WrapMissileRoll(const D2RL::PluginContext* context, char* why, size_t whySize) noexcept -> bool {
	namespace mut = D2RL::Mutations;
	const D2RL::MutationService* mutations = nullptr;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceStageFunctionWrapFieldEnd)) {
		std::snprintf(why, whySize, " FAILED (no function wrap service)");
		return false;
	}
	const mut::FunctionWrapRequest request {.structSize = mut::FunctionWrapRequestSize,
	                                        .functionRva = d2r::rva::MissileCritRoll,
	                                        .expectedRevision = MissileRollRevision,
	                                        .wrapper = reinterpret_cast<void*>(&MissileStrike)};
	mut::TransactionHandle transaction = 0;
	mut::OperationHandle operation = 0;
	mut::Result result = mutations->beginTransaction(context, &transaction);
	if (result != mut::Result::Success) {
		std::snprintf(why, whySize, " FAILED (transaction result %u)", static_cast<unsigned>(result));
		return false;
	}
	result = mutations->stageFunctionWrap(context, transaction, &request, &operation);
	mut::CommitResult commit {.structSize = mut::CommitResultSize};
	if (result == mut::Result::Success) {
		result = mutations->commit(context, transaction, &commit);
	}
	if (result != mut::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		std::snprintf(why, whySize, " FAILED (wrap result %u, reason %u)", static_cast<unsigned>(result),
		              static_cast<unsigned>(commit.failureReason));
		return false;
	}
	return true;
}

}  // namespace

auto MissileStrike(Unit* unit, Unit* weapon) noexcept -> uint64_t {
	if (unit == nullptr) {
		return 0;
	}
	const Strike s = RollStrike(unit, weapon);
	CountStrike(s);
	if (Tracing()) {
		TraceRoll("missile", unit, weapon, s, "");
	}
	return s.kind != 0 ? 1 : 0;
}

auto TraceWeaponStrike(Unit* attacker, Unit* weapon, const Strike& s, uint32_t before, uint32_t after, int32_t multiplier) noexcept
	-> void {
	if (Tracing()) {
		char damage[80];
		std::snprintf(damage, sizeof(damage), ", physical %u -> %u (x%d%%)", before, after, multiplier);
		TraceRoll("weapon", attacker, weapon, s, damage);
	}
}

}  // namespace itemrules

static void InstallItemMissileStrike(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	static char why[80] = "";
	const bool on = WrapMissileRoll(context, why, sizeof(why));
	if (!on) {
		plog::Error("missile strike:%s: arrows, bolts and thrown weapons keep D2R's critical and deadly strike", why);
	}
	rule(on, "missile strike", why);
	if (!context->RegisterConsoleCommand("strike-trace", StrikeTraceCommand,
	                                     "`strike-trace on|off` (dev) logs each critical and deadly strike roll and each hit's physical damage.")) {
		plog::Warn("strike-trace: the console command is not registered");
	}
}
PD2R_ITEM_RULE(InstallItemMissileStrike, 30)
