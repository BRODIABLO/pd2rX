// sacrifice
#include "common.h"
#include "registry.h"

#include "ai_registry.h"
#include "../item_rules.h"
#include "line_spread.h"
#include "log.h"
#include "../missile_functions.h"
#include "parry_roll.h"
#include "pd2_engine.h"
#include "sig.h"
#include "sig_hook.h"
#include "skill_router.h"
#include "../skill_functions.h"
#include "sacrifice_blast.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/console.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <map>
#include <mutex>
#include <span>
#include <string_view>

using namespace pd2r::skills;

namespace {

// --- Sacrifice's corpse explosion (#1994, docs/features/core-rules.md "Sacrifice corpse explosion") ----------------
// PD2 wraps 1.13c's damage deal (+0xdcf20) in ProjectDiablo.dll 0x103025c0 (PD2.gpr 0x103025b0). After the deal, a hit
// with result flag 2 (the killing hit) whose attacker's current skill is Sacrifice (96) puts state sacrifice_explosion
// on the victim and queues an event at frame + clamp(death animation ticks - 6, 3, 30) carrying the overkill: the damage
// total (block +0x4c) minus stat previous_hitpoints, the life PD2's hit apply copy (0x103059a0) stores just before the
// life loss, at least 0. The event's callback (0x10303aa0, PD2.gpr 0x10303a90) hits every unit within calc3 of the
// corpse for physical damage = Param5 % of the monster's average monlvl life + Param6 % of the overkill.
// D2RLoader 1.4.2 replaces the deal, so its kill call has no bytes to patch; the rule listens instead (CombatService,
// BRODIABLO/Diablo#1422). The hit result comes after the life loss, the kill and the hit reaction, as PD2's step comes
// after the deal. It gives only the life the hit removed, so the hit listener, which runs just before the loss, keeps the
// whole damage and the life it meets (absorbed life added), and hitId joins the two. Neither listener changes the hit.
// (game, unit, type, frame, callback, a6, a7, a8): AddUnitEvent (0x48b720) is this with callback 0. The event loop
// (0x48c545) calls callback(game, unit, type, a6, a7) at the frame in place of the type's handler. D2R's own user is
// the object event of 0x590b00 (type 14, callback 0x595000); no RemoveUnitEvent call names 14. PD2 uses 1.13c's type 7,
// which D2R's 0x4a1820 removes from dead monsters.

// (game, unit, type, frame, callback, a6, a7, a8): AddUnitEvent (0x48b720) is this with callback 0. The event loop
// (0x48c545) calls callback(game, unit, type, a6, a7) at the frame in place of the type's handler. D2R's own user is
// the object event of 0x590b00 (type 14, callback 0x595000); no RemoveUnitEvent call names 14. PD2 uses 1.13c's type 7,
// which D2R's 0x4a1820 removes from dead monsters.

constexpr int32_t UnitEventCallback = 14;
// (dataFlag, monstats id, expansion, difficulty, level, flags, int32* out, 0): 1.13c D2Common #11089. Flags 1 fills
// out[0] / out[1] with the row's min / max life at that level (monlvl HP x monstats minHP / maxHP / 100).

// (dataFlag, monstats id, expansion, difficulty, level, flags, int32* out, 0): 1.13c D2Common #11089. Flags 1 fills
// out[0] / out[1] with the row's min / max life at that level (monlvl HP x monstats minHP / maxHP / 100).
// (out, game, unit): byte +0 difficulty, int32 +4 and byte +8 non-zero for an expansion game, as the monster stat
// set-up 0x588d50 reads them before MonLevelStats

// (out, game, unit): byte +0 difficulty, int32 +4 and byte +8 non-zero for an expansion game, as the monster stat
// set-up 0x588d50 reads them before MonLevelStats
// Unit animation (D2Common Units.cpp 0x34c880): +0x64 frames << 8, +0x68 uint16 speed (256 = a frame a tick), +0x70 the
// animation data: 1.13c's +0x48, +0x4c, +0x50

// Unit animation (D2Common Units.cpp 0x34c880): +0x64 frames << 8, +0x68 uint16 speed (256 = a frame a tick), +0x70 the
// animation data: 1.13c's +0x48, +0x4c, +0x50
constexpr int UnitAnimFrames = 0x64, UnitAnimSpeed = 0x68, UnitAnimData = 0x70;

constexpr int32_t SkillSacrifice = pd2::sacrifice::SkillId, StatLevel = 12, UnitMissile = 3;

constexpr int MsSrvHitFunc = 0x2e;  // missiles record, uint16 pSrvHitFunc (field table 0x3c2690 in 1.4.2's image)

constexpr uint32_t OverkillMask = 0x0fffffff;  // PD2 packs the owner's unit type in the event value's top 4 bits


int32_t g_sacrificeState = -1;  // states.txt sacrifice_explosion (ours 269, PD2 223)

const D2RL::CombatService* g_combat = nullptr;

const D2RL::UnitService* g_units = nullptr;

std::atomic<bool> g_trace {false};  // `sacrifice-trace on`, a test aid, off at start

// The hits about to take life: the whole damage and the life it meets (PD2's previous_hitpoints), in 1/256
thread_local pd2::sacrifice::OpenHits t_hits;

struct SacrificeHit {
	d2r::LeapKnockback* block;
	int64_t victims;
};

// One unit in range (PD2's 0x10304aa0): a copy of the block through the area apply

// One unit in range (PD2's 0x10304aa0): a copy of the block through the area apply
auto SacrificeBlastOne(d2r::AreaContext* area, Unit* victim) noexcept -> int32_t {
	auto* hit = static_cast<SacrificeHit*>(area->arg);
	d2r::LeapKnockback damage;
	d2r::CopyRolled(*hit->block, damage);
	d2r::Engine<void (*)(Game*, Unit*, Unit*, void*) noexcept>(d2r::sig::AreaApply)(static_cast<Game*>(area->game),
	                                                                               area->unit, victim, &damage);
	hit->victims += (damage.resultFlags & d2r::rva::ResultHit) != 0 ? 1 : 0;
	d2r::ReleaseDamage(damage);
	return 1;
}

// The event (PD2's 0x10303aa0): the corpse explosion

// The event (PD2's 0x10303aa0): the corpse explosion
auto SacrificeBlast(Game* game, Unit* corpse, int32_t /*type*/, int32_t ownerId, int32_t value) noexcept -> int64_t {
	using namespace d2r::rva;
	if (game == nullptr || corpse == nullptr) {
		return 0;
	}
	const auto packed = static_cast<uint32_t>(value);
	Unit* owner = d2r::Engine<Unit* (*)(Game*, int32_t, int32_t) noexcept>(d2r::sig::FindUnit)(
		game, static_cast<int32_t>(packed >> 28), ownerId);
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, SkillSacrifice);
	int32_t x = 0, y = 0;
	if (owner == nullptr || At<uint32_t>(owner, UnitType) >= 6 || At<int32_t>(corpse, UnitType) != UnitMonster ||
	    skill == nullptr || !d2r::UnitXY(corpse, &x, &y)) {
		return 0;
	}
	int32_t radius = At<int32_t>(skill, SkParam4);  // an owner without the skill: Param4, as PD2's
	void* unitSkill = d2r::Engine<void* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::GetUnitSkill)(owner, SkillSacrifice, 0);
	int32_t level = 0;
	if (unitSkill != nullptr) {
		level = d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(owner, unitSkill, 1);
		radius = d2r::EvalCalc(game, owner, skill, SkCalc3, SkillSacrifice, level);
	}
	uint8_t info[16] = {};
	d2r::Engine<void* (*)(void*, Game*, Unit*) noexcept>(d2r::sig::GameMonsterInfo)(info, game, corpse);
	const int32_t expansion = (info[8] != 0 || At<int32_t>(info, 4) != 0) ? 1 : 0;
	const int32_t monLevel = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(corpse, StatLevel, 0);
	int32_t life[32] = {};  // the stats record; flags 1 writes [0] and [1]
	d2r::Engine<int64_t (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, int32_t*, int32_t) noexcept>(
		d2r::sig::MonLevelStats)(dataFlag, At<int32_t>(corpse, UnitClassId), expansion, info[0], monLevel, 1, life, 0);
	const int32_t overkill = static_cast<int32_t>(packed & OverkillMask);
	const int32_t param5 = At<int32_t>(skill, SkParam5), param6 = At<int32_t>(skill, SkParam6);
	const auto [base, extra] = pd2::sacrifice::BlastDamage(life[0], life[1], param5, overkill, param6);
	d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateBit)(corpse, g_sacrificeState, 0);
	// srvmissilea (sacrificecorpseexplosion): the guts, from the corpse at skill level 1, as PD2's
	d2r::MissileParams params;
	std::memset(&params, 0, sizeof(params));
	params.flags = MissileAtXY;
	params.owner = corpse;
	params.origin = corpse;
	params.missile = At<int16_t>(skill, SkSrvMissileA);
	params.x = params.targetX = x;
	params.y = params.targetY = y;
	params.skill = SkillSacrifice;
	params.skillLevel = 1;
	const bool guts = d2r::ValidMissile(dataFlag, params.missile) && d2r::api.createMissile(game, &params) != nullptr;
	d2r::LeapKnockback block;
	block.resultFlags = ResultHit;  // PD2's block: hit flags 0, result 1, the physical damage only
	*reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(&block) + DmgPhys) = base + extra;
	SacrificeHit hit {&block, 0};
	d2r::AreaCenter center {d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(corpse), x, y};
	d2r::Engine<AreaFn>(d2r::sig::AreaUnits)(game, owner, &center, radius, AreaUnitMask, SacrificeBlastOne, &hit, 0);
	d2r::ReleaseDamage(block);
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("sacrifice: blast of corpse %d (class %d, level %d): damage %d = %d (%d%% of life %d-%d) + %d (%d%% of overkill %d) "
		           "in 1/256, radius %d, skill level %d, %lld unit(s) hit",
		           At<int32_t>(corpse, UnitIdField), At<int32_t>(corpse, UnitClassId), monLevel, base + extra, base, param5, life[0],
		           life[1], extra, param6, overkill, radius, level, static_cast<long long>(hit.victims));
	}
	return 0;
}

// Whether a missile of the skill can damage an area on the server: the skill's row launches one, or a missile row with a
// server hit function names the skill (Hydra's fireball). Holy Light's holylightdelay has no hit function: it only draws.
auto HasServerMissile(uint32_t dataFlag, int32_t skillId) noexcept -> bool {
	using namespace d2r::rva;
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	if (skill == nullptr || pd2::sacrifice::MissileOnlyDraws(At<uint16_t>(skill, SkSrvDoFunc))) {
		return false;
	}
	for (const int field : {SkSrvMissile, SkSrvMissileA, SkSrvMissileA + 2, SkSrvMissileA + 4}) {
		const int32_t missile = At<int16_t>(skill, field);
		if (missile > 0 && d2r::ValidMissile(dataFlag, missile)) {
			return true;
		}
	}
	const auto record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MissileRecord);
	for (int32_t id = 0; d2r::ValidMissile(dataFlag, id); ++id) {
		const uint8_t* row = record(dataFlag, id);
		if (row != nullptr && At<int16_t>(row, MsSkill) == skillId && At<uint16_t>(row, MsSrvHitFunc) != 0) {
			return true;
		}
	}
	return false;
}

// The killer as D2R's deal has it (a missile's shooter), read inside withNativeUnit: the native pointers end with it.
//
// The chain (#2043): an explosion's kill arrives here with the killer as attacker (AreaApply -> DealDamage), so a killer
// still on Sacrifice queues the next one. A missile kill explodes as in PD2's 0x103025c0 only when the missile's skill is
// Sacrifice and the walked owner (a pet up to its player, 0x10374a60) has the skill: the guts missile of a pet's corpse,
// never a Blessed Hammer.
struct Killer {
	pd2::sacrifice::Kill kill;
	bool found;
	int32_t type, id;            // the attacker
	int32_t ownerType, ownerId;  // the walked owner, whom PD2 queues as the killer
};

void ReadKiller(const D2RL::PluginContext*, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* nativeUnit, void* out) noexcept {
	using namespace d2r::rva;
	auto* game = reinterpret_cast<Game*>(nativeGame);
	auto* attacker = reinterpret_cast<Unit*>(nativeUnit);
	auto& killer = *static_cast<Killer*>(out);
	if (game == nullptr) {
		return;
	}
	if (At<int32_t>(attacker, UnitType) == UnitMissile) {
		attacker = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, attacker);
		if (attacker == nullptr || At<int32_t>(attacker, UnitType) == UnitMissile) {
			return;
		}
	}
	Unit* owner = At<int32_t>(attacker, UnitType) == UnitMonster && g_petOwner != nullptr ? g_petOwner(attacker) : nullptr;
	owner = owner != nullptr ? owner : attacker;
	auto& kill = killer.kill;
	if (kill.missile) {
		kill.ownerHasSacrifice =
			d2r::Engine<void* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::GetUnitSkill)(owner, SkillSacrifice, 0) != nullptr;
	} else {
		void* current = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(attacker);
		kill.currentSkill = current != nullptr ? UnitSkillIdOf(current) : 0;
		kill.hitSkillHasMissile = kill.currentSkill == SkillSacrifice && !kill.melee && kill.hitSkill > 0 &&
		                          kill.hitSkill != SkillSacrifice && HasServerMissile(d2r::DataFlag(game), kill.hitSkill);
	}
	killer.type = At<int32_t>(attacker, UnitType);
	killer.id = At<int32_t>(attacker, UnitIdField);
	killer.ownerType = At<int32_t>(owner, UnitType);
	killer.ownerId = At<int32_t>(owner, UnitIdField);
	killer.found = true;
}

struct Death {
	const Killer* killer;
	int32_t total, before;
	bool known;  // the hit listener saw this hit
};

// The victim, inside withNativeUnit: queue its explosion
void QueueBlast(const D2RL::PluginContext*, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* nativeUnit, void* in) noexcept {
	using namespace d2r::rva;
	auto* game = reinterpret_cast<Game*>(nativeGame);
	auto* victim = reinterpret_cast<Unit*>(nativeUnit);
	const auto& death = *static_cast<const Death*>(in);
	const auto& [kill, found, type, id, ownerType, ownerId] = *death.killer;
	if (game == nullptr) {
		return;
	}
	const auto verdict = pd2::sacrifice::Judge(kill);
	const int32_t overkill = pd2::sacrifice::Overkill(death.total, death.before);
	const int32_t delay = pd2::sacrifice::Delay(At<void*>(victim, UnitAnimData) != nullptr, At<uint32_t>(victim, UnitAnimFrames),
	                                            At<uint16_t>(victim, UnitAnimSpeed));
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("sacrifice: kill of %d (class %d) by unit type %d id %d: %s; hit skill %d%s%s, current skill %d; damage %d, life "
		           "before %d, overkill %d in 1/256%s, delay %d",
		           At<int32_t>(victim, UnitIdField), At<int32_t>(victim, UnitClassId), type, id, pd2::sacrifice::Name(verdict),
		           kill.hitSkill, kill.missile ? " (missile)" : "", kill.hitSkillHasMissile ? " (has missiles)" : "", kill.currentSkill,
		           death.total, death.before, overkill, death.known ? "" : " (hit not seen)", delay);
	}
	if (verdict != pd2::sacrifice::Verdict::Explodes) {
		return;
	}
	d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateBit)(victim, g_sacrificeState, 1);
	d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateGfxFlag)(victim, g_sacrificeState, 1);
	const uint32_t value = (static_cast<uint32_t>(overkill) & OverkillMask) | static_cast<uint32_t>(ownerType) << 28;
	d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::AddUnitEventCallback)(
		game, victim, UnitEventCallback, At<int32_t>(game, GameFrame) + delay, reinterpret_cast<void*>(&SacrificeBlast), ownerId,
		static_cast<int32_t>(value), 0);
}

// Last in the chain, so it reads the total the game will use
void KeepHit(const D2RL::PluginContext*, D2RL::Combat::HitEvent* event, void*) noexcept {
	if (event != nullptr && event->structSize >= D2RL::Combat::HitEventSize) {
		t_hits.Keep({event->hit.hitId, event->total, event->lifeBefore});
	}
}

void HitResult(const D2RL::PluginContext* context, const D2RL::Combat::HitResultEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < D2RL::Combat::HitResultEventSize) {
		return;
	}
	const pd2::sacrifice::Hit hit = t_hits.Take(event->hit.hitId);
	if ((event->result & D2RL::Combat::HitResultDied) == 0) {
		return;
	}
	Killer killer {};
	killer.kill.missile = (event->hit.flags & D2RL::Combat::HitMissile) != 0;
	killer.kill.melee = (event->hit.flags & D2RL::Combat::HitMelee) != 0;
	killer.kill.hitSkill = static_cast<int32_t>(event->hit.skillId);
	if (g_units->withNativeUnit(context, event->hit.attacker, ReadKiller, &killer) != D2RL::Units::Result::Success || !killer.found) {
		return;
	}
	const bool known = hit.id != 0;  // without the hit, the result's own numbers give no overkill
	Death death {&killer, known ? hit.total : event->total, known ? hit.lifeBefore : event->lifeBefore, known};
	(void)g_units->withNativeUnit(context, event->hit.target, QueueBlast, &death);
}

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("sacrifice-trace: usage `sacrifice-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "sacrifice-trace: on" : "sacrifice-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// Null when both listeners are in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	namespace combat = D2RL::Combat;
	if (context->QueryService(&g_combat) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceRegisterHitResultListenerFieldEnd)) {
		return "no hit result service";
	}
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no native unit service";
	}
	const combat::HitListener hit {.structSize = combat::HitListenerSize, .priority = INT32_MIN, .callback = KeepHit};
	const combat::HitResultListener result {.structSize = combat::HitResultListenerSize, .callback = HitResult};
	combat::ListenerHandle handle = combat::InvalidHandle;
	if (g_combat->registerHitListener(context, &hit, &handle) != combat::Result::Success) {
		return "hit listener refused";
	}
	return g_combat->registerHitResultListener(context, &result, &handle) == combat::Result::Success ? nullptr
	                                                                                                : "hit result listener refused";
}

}  // namespace

auto InstallSacrifice(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	g_sacrificeState = StateRow(context, "sacrifice_explosion");
	const char* why = g_sacrificeState < 0 ? "states.txt has no sacrifice_explosion" : Listen(context);
	if (why == nullptr) {
		plog::Info("sacrifice: corpse explosion on (hit result listener)");
		if (!context->RegisterConsoleCommand("sacrifice-trace", TraceCommand,
		                                     "`sacrifice-trace on|off` (dev) logs each kill's Sacrifice verdict and each corpse explosion.")) {
			plog::Warn("sacrifice-trace: the console command is not registered");
		}
	} else {
		plog::Error("sacrifice: corpse explosion FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; sacrifice corpse explosion%s%s%s", why == nullptr ? "" : " FAILED (",
		              why == nullptr ? "" : why, why == nullptr ? "" : ")");
	}
	return why == nullptr;
}

PD2R_RULE(InstallSacrifice, -50)
