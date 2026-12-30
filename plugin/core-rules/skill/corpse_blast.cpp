// Corpse Explosion and Death Sentry's blast also deal the skill's own damage (srvdo 55, #3611).
//
// ProjectDiablo.dll 0x103afbb0 is 1.13c's srvdo 55 (the corpse-life damage, split by calc3) with two calls added before
// the area hit, into the same damage block: the skill's elemental roll (D2Game 0x9f210) and its physical roll (D2Game
// 0x9f1a0). D2R 95032's srvdo 55 (0x559dc0 -> 0x55da50) copies the block for each unit it hits (0x55a350), and each copy
// goes through the loader's deal. So nothing inside the body is redirected: the function is wrapped (sdk_functions.h) to
// name the cast, and CombatService's damage build listener (SDK 0.6.0) adds the cast's one roll to each of its hits before
// resistance. As in the copy, a unit past half the radius (no corpse physical) gets no physical part.
// The skill's elemental roll and its physical range are D2R's own functions: no SDK service gives them.
// Srvdo 153 (Sigil Death Explosion) shares the body but not the slot, so it stays D2R's; NihlathakCorpseExplosion has no
// damage of its own, so both add 0.
#include "common.h"
#include "log.h"
#include "pd2_engine.h"
#include "../sdk_functions/sdk_functions.h"
#include "registry.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>
#include <utility>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace combat = D2RL::Combat;

constexpr int CorpseBlastSlot = 55;
// The damage block's amounts in the order of combat::DamageType
constexpr int BlockAmount[] = {d2r::rva::DmgPhys, d2r::rva::DmgFire, d2r::rva::DmgLight,
                               d2r::rva::DmgCold, d2r::rva::DmgMagic, d2r::rva::DmgPoison};
constexpr size_t Physical = static_cast<size_t>(combat::DamageType::Physical), Fire = static_cast<size_t>(combat::DamageType::Fire);

SrvDoFn g_stock = nullptr;
const D2RL::CombatService* g_combat = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::PluginContext* g_context = nullptr;
std::atomic<bool> g_trace {false};  // `corpse-blast-trace on`, a test aid, off at start

struct Cast {
	Game* game;
	Unit* unit;
	int32_t skill, level;
	D2RL::UnitHandle caster;
	bool rolled;
	int32_t corpseFire;  // the corpse's fire damage, the same on every unit of the blast
	int32_t added[std::size(BlockAmount)];
};
thread_local Cast* t_cast = nullptr;  // the srvdo 55 cast whose hits are running

// PD2's order: elemental, then physical (1.13c +0x9f1a0: min + rand(max - min)). Once a cast, at its first hit.
void Roll(Cast& cast) noexcept {
	cast.rolled = true;
	d2r::DamageBlock block;
	d2r::Engine<void (*)(Unit*, void*, int32_t, int32_t) noexcept>(d2r::sig::ElementalDamage)(cast.unit, &block, cast.skill,
	                                                                                        cast.level);
	for (size_t i = 0; i < std::size(BlockAmount); ++i) {
		cast.added[i] = At<int32_t>(&block, BlockAmount[i]);
	}
	d2r::ReleaseDamage(block);
	const auto physical = [&](const sigscan::Entry& bound) {
		return d2r::Engine<int32_t (*)(uint32_t, Unit*, int32_t, int32_t, int32_t) noexcept>(bound)(
			d2r::DataFlag(cast.game), cast.unit, cast.skill, cast.level, 0);
	};
	const int32_t min = physical(d2r::sig::SkillPhysMin), max = physical(d2r::sig::SkillPhysMax);
	uint32_t spread = 0;
	if (max > min && g_units->rollUnitRandom(g_context, cast.caster, static_cast<uint32_t>(max - min), &spread) !=
	                     D2RL::Units::Result::Success) {
		spread = 0;  // refused: the minimum
	}
	cast.added[Physical] += min + static_cast<int32_t>(spread);
}

void DamageBuild(const D2RL::PluginContext*, combat::DamageBuildEvent* event, void*) noexcept {
	Cast* const cast = t_cast;
	if (cast == nullptr || event == nullptr || event->structSize < combat::DamageBuildEventAilmentsFieldEnd) {
		return;
	}
	// D2RLoader 1.4.2 names no skill (0) on a hit of D2R's area damage. A kill can set off another effect inside these hits.
	// Another skill, unit or missile tells it apart; an area effect of the same caster names none, so only its fire damage does
	const combat::HitIdentity& hit = event->hit;
	const int32_t fire = event->nativeDamage[Fire];
	const bool own = hit.attacker == cast->caster && (hit.skillId == 0 || hit.skillId == static_cast<uint32_t>(cast->skill)) &&
	                 (hit.flags & combat::HitMissile) == 0 && (!cast->rolled || fire == cast->corpseFire);
	if (own) {
		if (!cast->rolled) {
			cast->corpseFire = fire;
			Roll(*cast);
		}
		for (size_t i = 0; i < std::size(BlockAmount); ++i) {
			if (i != Physical || event->nativeDamage[Physical] > 0) {
				event->damage[i] += cast->added[i];
			}
		}
	}
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("corpse-blast: skill %d level %d, hit of skill %u%s: physical %d -> %d, fire %d -> %d in 1/256", cast->skill,
		           cast->level, hit.skillId, own ? "" : " (not this blast's)", event->nativeDamage[Physical], event->damage[Physical],
		           fire, event->damage[Fire]);
	}
}

auto SrvDoCorpseBlast(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	Cast cast {.game = game, .unit = unit, .skill = skillId, .level = level};
	const bool known = game != nullptr && unit != nullptr &&
	                   g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(unit), &cast.caster) ==
	                       D2RL::Units::Result::Success;
	Cast* const outer = std::exchange(t_cast, known ? &cast : nullptr);
	const int64_t result = g_stock(game, unit, skillId, level);
	t_cast = outer;
	return result;
}

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("corpse-blast-trace: usage `corpse-blast-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "corpse-blast-trace: on" : "corpse-blast-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// Null when the damage is on, else why not
auto Install(const D2RL::PluginContext* context) noexcept -> const char* {
	g_context = context;
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceRollUnitRandomFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&g_combat) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceRegisterDamageBuildListenerFieldEnd)) {
		return "no damage build service";
	}
	// The listener first: alone it changes nothing (no cast is ever named)
	const combat::DamageBuildListener listener {.structSize = combat::DamageBuildListenerSize, .callback = DamageBuild};
	combat::ListenerHandle handle = combat::InvalidHandle;
	if (g_combat->registerDamageBuildListener(context, &listener, &handle) != combat::Result::Success) {
		return "damage build listener refused";
	}
	return d2r::sig::SrvDoTable.state == sigscan::State::Ok &&
	               sdk_functions::Wrap<SrvDoFn>(d2r::sig::SrvDoTable, CorpseBlastSlot, g_stock, &SrvDoCorpseBlast)
	           ? nullptr
	           : "srvdo 55 refused";
}

}  // namespace

auto InstallCorpseBlast(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Install(context);
	if (why == nullptr) {
		plog::Info("corpse-blast: the skill's own damage on (damage build listener)");
		if (!context->RegisterConsoleCommand("corpse-blast-trace", TraceCommand,
		                                     "`corpse-blast-trace on|off` (dev) logs the damage of each hit inside a corpse blast.")) {
			plog::Warn("corpse-blast-trace: the console command is not registered");
		}
	} else {
		plog::Error("corpse-blast: the skill's own damage FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; corpse blast%s", why == nullptr ? "" : " FAILED");
	}
	return why == nullptr;
}

PD2R_RULE(InstallCorpseBlast, 720)
