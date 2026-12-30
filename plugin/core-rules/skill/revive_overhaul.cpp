// Revive Overhaul (BRODIABLO/Diablo#849, decided in #834; ported from the standalone RuffnecKk plugin 2.4.0): revives
// follow the player, elite revives (champion, unique, superunique) are allowed, and an Aura Enchanted elite keeps its
// aura. Built on PD2R's own Revive code, whose sites stay PD2R's: the Revive do (srvdo 58, SrvDoRevive in
// summon_think.cpp, which calls this file's CaptureAura / RestoreAura around D2R's revive), the revive's first think and
// size cap (summon_think.cpp), its melee splash (aura event 32, revive_events.cpp, which replaces the standalone's own
// splash) and PD2R's pet leash after the minion step (pet_leash.cpp, the pre-think call redirect).
//
// Follow: D2R's minion step before each think (0x4a3a20, the code pet_leash.cpp's redirect calls first) tests the
// distance to the owner (0x596720, called at 0x4a3c05): within 1 it forces a scatter away from the owner, past 20 it
// sets a catch-up velocity bonus of 40 (0x4a7270 at 0x4a3c4a) and walks to within 19 (0x4a8090 at 0x4a3c61). For a
// monster in state 96 (revive) the three calls are redirected: no scatter; with no target (the unit its path is after,
// not the owner, alive) the catch-up starts past 8, with bonus 80, to within 4. Every other monster gets D2R's values.
// No SDK service runs inside an AI step, so each call is redirected (RedirectCall); the three are found by one unique
// signature over the whole branch, and no function entry is hooked (the standalone's entry detour on 0x596720 sat on
// every caller's path, town NPCs included: BRODIABLO/Diablo#654).
//
// Elite revives: D2R's server Revive validator (0x55a510; game, caster, corpse) rejects an elite. When it does, the
// corpse is admitted if it is a monster with an elite type flag whose monstats2 row has corpsesel and revive, dead,
// not consumed, and that D2R's switch-AI test (0x34c730) accepts with its unique check off and, for a superunique, its
// switchai check off too (BRODIABLO/Diablo#1116: an empty monstats switchai no longer refuses Lord De Seis); the boss,
// prime evil and state checks stay, so act bosses are still refused. The Revive do (0x55e7e0) asks the same validator
// (call at 0x55e8ec). The client's Revive selector asks the switch-AI test (its call at 0x96648): for an elite there
// the same checks are off. After each table load, Revive's compiled row (id 95, Classic, LoD and RotW banks) moves from
// D2R's route (selectproc 3, srvst 21, cltst 24, cltdo 0) to the one that submits an elite target (2, 0, 39, 36); an
// unknown route is left alone and elite revives stay off. No SDK service validates a Revive target or answers the
// switch-AI test, so the validator is hooked at its entry and the client call is redirected.
//
// Auras: before D2R's revive, an elite corpse with umod 30 (Aura Enchanted) has its right skill (the aura) and that
// skill's owner id read; after a revive that succeeded the aura is started again through D2R's aura start (0x438a70),
// unless another skill took the right slot. No aura is chosen or rerolled.
#include "common.h"
#include "registry.h"

#include "revive_overhaul.h"

#include "../item_rules.h"
#include "../sdk_functions/sdk_functions.h"
#include "log.h"
#include "part_registry.h"
#include "sig.h"
#include "sig_hook.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/lifecycle.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace rv = pd2rx::revive;

constexpr int32_t UnitTypeMonster = 1;
constexpr int GameDataContext = 0x106;                                   // uint8, the monstats2 lookup's first argument
constexpr int SkillRecord = 0x00, SkillOwnerGuid = 0x4c;                // a unit skill: its skills.txt record, owner id
constexpr uint32_t ReviveSkillId = 95, SkillsRowSize = 0x2ec;
constexpr size_t RowSelectProc = 0x35, RowSrvSt = 0x4c, RowSrvDo = 0x4e, RowCltSt = 0x148, RowCltDo = 0x14a;
constexpr uint32_t MaxLogs = 16;

// The minion step's owner branch, from the distance call to the catch-up walk: distance (E8 at +0), the scatter
// (`cmp eax,1 / jg`, then 0x4a7f50 with radius 0x13), the catch-up test (`cmp eax,0x14 / jle`), the velocity bonus
// (`mov r9b,0x28`, E8 at +69) and the walk (`mov r9b,0x13`, E8 at +92). One match (0x4a3c05).
constexpr const char* StepPattern =
	"E8 ?? ?? ?? ?? 83 F8 01 7F 25 44 39 7E 40 75 82 41 B1 13 C7 44 24 20 01 00 00 00 4C 8B C5 48 8B D3 48 8B CF E8 ?? ?? ?? "
	"?? 85 C0 75 34 EB 1B 83 F8 14 0F 8E ?? ?? ?? ?? 45 33 C0 41 B1 28 48 8B CB 41 8D 50 07 E8 ?? ?? ?? ?? 41 B1 13 66 44 89 "
	"7C 24 20 4C 8B C5 48 8B D3 48 8B CF E8 ?? ?? ?? ?? B8 01 00 00 00 E9";
constexpr uint32_t StepDistanceAt = 0, StepVelocityAt = 69, StepWalkAt = 92;

// The server Revive validator (0x55a510): prologue, the corpse's unit-type call (E8 at +19), `cmp eax,1 / jne`, then
// the line number 0x11e; the entry bytes the hook checks are the image's own.
constexpr const char* ValidatePattern =
	"48 89 5C 24 08 57 48 83 EC 30 48 8B F9 49 8B D8 49 8B C8 E8 ?? ?? ?? ?? 83 F8 01 75 3B 41 B8 1E 01 00 00";
constexpr uint8_t ValidateEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8b, 0xf9, 0x49, 0x8b, 0xd8,
                                     0x49, 0x8b, 0xc8, 0xe8, 0xa8, 0x14, 0xdf, 0xff, 0x83, 0xf8, 0x01, 0x75, 0x3b, 0x41, 0xb8, 0x1e};
// The client Revive selector's switch-AI test (call at 0x96648, E8 at +27): after its corpse test, the four flags 1, 1, 1, 1
constexpr const char* ClientGatePattern =
	"85 C0 0F 84 ?? ?? ?? ?? 41 B1 01 C6 44 24 20 01 45 0F B6 C1 41 0F B6 D1 48 8B CB E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 48 8B CB E8";
constexpr uint32_t ClientGateAt = 27;
// The switch-AI test (0x34c730; unit, state 143 check, unique check, boss check, switchai check)
constexpr const char* SwitchAiPattern =
	"48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 41 56 41 57 48 83 EC 20 45 0F B6 F1 45 0F B6 F8";
// The monster type-flag test (0x38e870; unit, mask): monster data (+0x10) word +0x1a against the mask
constexpr const char* TypeFlagPattern =
	"48 89 5C 24 10 57 48 83 EC 20 0F B7 FA 48 8B D9 48 85 C9 74 0A E8 ?? ?? ?? ?? 83 F8 01 74 19 48 8D 4C 24 30 C6 44 24 30 00 "
	"E8 ?? ?? ?? ?? 84 C0 74 01 CC 48 85 DB 74 29 48 8B CB E8 ?? ?? ?? ?? 83 F8 01 75 1C 48 8B 43 10 48 85 C0 74 13 66 85 78 1A";
// The umod list (0x38e310; unit): monster data +0x20
constexpr const char* UModsPattern =
	"40 53 48 83 EC 20 48 8B D9 48 85 C9 74 0A E8 ?? ?? ?? ?? 83 F8 01 74 19 48 8D 4C 24 30 C6 44 24 30 00 E8 ?? ?? ?? ?? 84 C0 "
	"74 01 CC 48 85 DB 74 20 48 8B CB E8 ?? ?? ?? ?? 83 F8 01 75 13 48 8B 43 10 48 85 C0 74 0A 48 83 C0 20 48 83 C4 20 5B C3";
// The monstats2 record (0x975b0; data context, class id)
constexpr const char* MonStats2Pattern =
	"48 89 5C 24 08 55 56 57 48 83 EC 30 48 63 F2 0F B6 E9 E8 ?? ?? ?? ?? 48 8B F8 48 8B DE 85 F6 78 09 48 3B 98 60 0F 00 00";
// The corpse-consumed test (0x33a9a0; unit, 0)
constexpr const char* CorpsePattern = "40 57 48 83 EC 20 48 8B F9 E8 ?? ?? ?? ?? 85 C0 74 46 41 B8 DB 0E 00 00";
// D2R's aura start (0x438a70; unit, 0, skill, owner id), as merc_ai.cpp finds it, and its right-skill call (0x438af6 ->
// 0x34b400; unit -> its right skill), E8 at +20
constexpr const char* AuraStartPattern = "41 83 F8 05 0F 84 ?? ?? ?? ?? 44 89 4C 24 20 55 41 56 41 57 48 83 EC 40 48 89 5C 24 "
                                         "60 45 8B F0 44 8B FA 48 8B E9 85 D2 75 1C 41 8D 57 55 E8";
constexpr const char* RightSkillCallPattern = "45 85 FF 74 0F 44 8B 44 24 78 41 8B D6 E8 ?? ?? ?? ?? EB 18 E8 ?? ?? ?? ?? 44 8B 44 24 78";
constexpr uint32_t RightSkillCallAt = 20;
// BRODIABLO/Diablo#1116, elite revives that come back. D2R's umod applier (0x49e860; unit): runs the umod init table
// (0x142395fe0, fn(unit, umod, 1)) for each umod in the unit's list, as the champion maker (0x49ab40) calls it after
// appending a umod. One match.
constexpr const char* ApplyUModsPattern =
	"40 55 56 48 83 EC 68 48 8B F1 E8 ?? ?? ?? ?? 48 8B E8 48 85 C0 0F 84 ?? ?? ?? ?? 48 89 9C 24 80 00 00 00";
// D2R's add skill (0x33efb0; unit, skill, level, 0, file, line), as summon_ai.cpp's Shadow Warrior think calls it
// (AiThink4.cpp line 0xbdd, E8 at +31 -> 0x5cf070); a skill added with no owner is found with owner id -1.
constexpr const char* AddSkillCallPattern =
	"C7 44 24 28 DD 0B 00 00 48 8D 05 ?? ?? ?? ?? 45 33 C9 44 8B C3 48 89 44 24 20 8B D6 49 8B CE E8";
constexpr uint32_t AddSkillCallAt = 31;
constexpr int MonDataNameSeed = 0x18, MonDataTypeFlags = 0x1a, MonDataSuperUnique = 0x2a;  // 0x38e370, 0x38e870, 0x38e3d0
constexpr int32_t NoOwner = -1;
constexpr int SuperUniqueClass = 0x08;  // superuniques record: int32 monstats row, read so at 0x531867 and 0x5c7170

using DistanceFn = int32_t (*)(Unit* monster, Unit* owner) noexcept;
using VelocityFn = void (*)(Unit* monster, int32_t mode, int32_t velocity, uint8_t bonus) noexcept;
using WalkFn = int32_t (*)(Game*, Unit* monster, Unit* owner, uint8_t distance, uint16_t flags) noexcept;
using HasStateFn = int32_t (*)(Unit*, int32_t) noexcept;
using ValidateFn = int32_t (*)(Game*, Unit* caster, Unit* corpse) noexcept;
using SwitchAiFn = bool (*)(Unit*, bool state143, bool unique, bool boss, bool switchAi) noexcept;
using TypeFlagFn = bool (*)(Unit*, uint16_t mask) noexcept;
using UModsFn = const uint8_t* (*)(Unit*) noexcept;
using MonStats2Fn = const uint8_t* (*)(uint8_t context, int32_t classId) noexcept;
using CorpseFn = int32_t (*)(Unit*, int32_t) noexcept;
using UnitDeadFn = int32_t (*)(Unit*) noexcept;
using RightSkillFn = void* (*)(Unit*) noexcept;
using AuraStartFn = void (*)(Unit*, int32_t zero, int32_t skill, int32_t ownerGuid) noexcept;
using ApplyUModsFn = void (*)(Unit*) noexcept;
using AddSkillFn = void* (*)(Unit*, int32_t skill, int32_t level, int32_t zero, const char* file, int32_t line) noexcept;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
leash::Engine g_leash;
HasStateFn g_hasState = nullptr;
UnitDeadFn g_unitDead = nullptr;
DistanceFn g_distance = nullptr;
VelocityFn g_velocity = nullptr;
WalkFn g_walk = nullptr;
ValidateFn g_validate = nullptr;
SwitchAiFn g_switchAi = nullptr;      // D2R's test itself (never hooked)
SwitchAiFn g_clientSwitchAi = nullptr;  // the client call's old target
TypeFlagFn g_typeFlag = nullptr;
UModsFn g_umods = nullptr;
MonStats2Fn g_monStats2 = nullptr;
CorpseFn g_corpse = nullptr;
RightSkillFn g_rightSkill = nullptr;
AuraStartFn g_auraStart = nullptr;
ApplyUModsFn g_applyUMods = nullptr;
AddSkillFn g_addSkill = nullptr;
std::atomic<bool> g_followOn {false}, g_eliteOn {false}, g_auraOn {false}, g_routeReady {false}, g_keepOn {false};

std::atomic<uint32_t> g_scatters {0}, g_catchUps {0}, g_follows {0}, g_eliteAdmits {0}, g_clientElites {0}, g_routes {0},
	g_auraKept {0}, g_auraConflicts {0};

// The minion step's monster and its policy, set by the distance call and read by the two calls after it in that branch
thread_local Unit* t_stepMonster = nullptr;
thread_local rv::Policy t_stepPolicy {};

auto IsRevive(Unit* unit) noexcept -> bool {
	return unit != nullptr && g_hasState(unit, pd2r::skills::StateRevive) != 0;
}

// The revive is after something: its path's unit, not the owner, alive
auto HasTarget(Unit* monster, Unit* owner) noexcept -> bool {
	Game* game = At<Game*>(monster, d2r::rva::UnitGame);
	if (game == nullptr) {
		return false;
	}
	Unit* target = g_leash.pathTarget(game, monster);
	return target != nullptr && target != owner && target != monster && g_leash.isDead(target) == 0;
}

auto StepDistance(Unit* monster, Unit* owner) noexcept -> int32_t {
	const int32_t distance = g_distance(monster, owner);
	t_stepMonster = nullptr;
	if (!IsRevive(monster)) {
		return distance;
	}
	rv::TrackRevive(monster, owner);  // BRODIABLO/Diablo#1115: kept at leave
	const rv::Policy policy = rv::SelectPolicy(true, HasTarget(monster, owner));
	t_stepMonster = monster;
	t_stepPolicy = policy;
	const int32_t changed = rv::LeashDistance(distance, policy);
	if (changed != distance) {
		++(distance <= rv::ScatterMaxDistance ? g_scatters : g_catchUps);
	}
	return changed;
}

void StepVelocity(Unit* monster, int32_t mode, int32_t velocity, uint8_t bonus) noexcept {
	if (monster != nullptr && monster == t_stepMonster) {
		bonus = rv::CatchUpBonus(bonus, t_stepPolicy);
	}
	g_velocity(monster, mode, velocity, bonus);
}

auto StepWalk(Game* game, Unit* monster, Unit* owner, uint8_t distance, uint16_t flags) noexcept -> int32_t {
	if (monster != nullptr && monster == t_stepMonster) {
		const uint8_t changed = rv::WalkDistance(distance, t_stepPolicy);
		if (changed != distance) {
			const uint32_t total = ++g_follows;
			if (total <= MaxLogs) {
				plog::Info("revive overhaul: follow to %u (was %u) total=%u", changed, distance, total);
			}
		}
		distance = changed;
	}
	t_stepMonster = nullptr;
	return g_walk(game, monster, owner, distance, flags);
}

// An elite corpse that only D2R's unique rejection keeps from Revive
auto IsEliteCorpse(Game* game, Unit* corpse) noexcept -> bool {
	if (game == nullptr || corpse == nullptr || At<int32_t>(corpse, d2r::rva::UnitType) != UnitTypeMonster ||
	    !g_typeFlag(corpse, rv::EliteMask)) {
		return false;
	}
	const int32_t classId = At<int32_t>(corpse, d2r::rva::UnitClassId);
	const uint8_t* monstats2 = classId >= 0 ? g_monStats2(At<uint8_t>(game, GameDataContext), classId) : nullptr;
	if (monstats2 == nullptr || !rv::MonStats2AllowsRevive(monstats2[4], monstats2[5]) || g_unitDead(corpse) == 0 ||
	    g_corpse(corpse, 0) == 0) {
		return false;
	}
	const rv::SwitchAiChecks checks = rv::ReviveSwitchAiChecks(true, g_typeFlag(corpse, rv::SuperUniqueFlag));
	return g_switchAi(corpse, true, checks.unique, true, checks.switchAi);
}

auto Validate(Game* game, Unit* caster, Unit* corpse) noexcept -> int32_t {
	if (corpse != nullptr && corpse == rv::RestoringRevive()) {
		return 1;  // BRODIABLO/Diablo#1115: a kept revive raised on join, alive by design
	}
	const int32_t stock = g_validate(game, caster, corpse);
	if (stock != 0 || !g_routeReady.load(std::memory_order_acquire) || !IsEliteCorpse(game, corpse)) {
		return stock;
	}
	const uint32_t total = ++g_eliteAdmits;
	if (total <= MaxLogs) {
		plog::Info("revive overhaul: elite corpse admitted classId=%d total=%u", At<int32_t>(corpse, d2r::rva::UnitClassId), total);
	}
	return 1;
}

auto ClientSwitchAi(Unit* monster, bool state143, bool unique, bool boss, bool switchAi) noexcept -> bool {
	const bool elite = unique && monster != nullptr && g_routeReady.load(std::memory_order_acquire) && g_typeFlag(monster, rv::EliteMask);
	const rv::SwitchAiChecks checks = rv::ReviveSwitchAiChecks(elite, elite && g_typeFlag(monster, rv::SuperUniqueFlag));
	const bool result = g_clientSwitchAi(monster, state143, unique && checks.unique, boss, switchAi && checks.switchAi);
	if (elite && result) {
		++g_clientElites;
	}
	return result;
}

auto ReadRoute(const void* row) noexcept -> rv::Route {
	rv::Route route;
	std::memcpy(&route.selectProc, static_cast<const uint8_t*>(row) + RowSelectProc, 1);
	std::memcpy(&route.srvSt, static_cast<const uint8_t*>(row) + RowSrvSt, 2);
	std::memcpy(&route.srvDo, static_cast<const uint8_t*>(row) + RowSrvDo, 2);
	route.srvDo = static_cast<int16_t>(sdk_functions::SkillsTxtNumber(route.srvDo));
	std::memcpy(&route.cltSt, static_cast<const uint8_t*>(row) + RowCltSt, 2);
	std::memcpy(&route.cltDo, static_cast<const uint8_t*>(row) + RowCltDo, 2);
	return route;
}

template <typename T>
auto WriteField(void* row, size_t offset, T value) noexcept -> bool {
	auto* at = static_cast<uint8_t*>(row) + offset;
	DWORD old = 0;
	if (VirtualProtect(at, sizeof(value), PAGE_READWRITE, &old) == 0) {
		return false;
	}
	std::memcpy(at, &value, sizeof(value));
	DWORD ignored = 0;
	return VirtualProtect(at, sizeof(value), old, &ignored) != 0;
}

auto WriteRoute(void* row, const rv::Route& route) noexcept -> bool {
	return WriteField(row, RowSelectProc, route.selectProc) && WriteField(row, RowSrvSt, route.srvSt) &&
	       WriteField(row, RowCltSt, route.cltSt) && WriteField(row, RowCltDo, route.cltDo);
}

// Game thread, after each table load: Revive's row in each bank to the elite route, all three or none
void __cdecl RouteRevive(const D2RL::PluginContext*, const D2RL::Lifecycle::DataTablesLoadedEvent*, void*) noexcept {
	namespace dt = D2RL::DataTables;
	g_routeReady.store(false, std::memory_order_release);
	void* rows[3] = {};
	bool needs[3] = {};
	bool valid = true;
	int i = 0;
	for (const dt::Bank bank : {dt::Bank::Classic, dt::Bank::Lod, dt::Bank::Rotw}) {
		dt::RowView view {.structSize = dt::RowViewSize};
		if (g_tables->findRowById(g_context, bank, dt::TableId::Skills, ReviveSkillId, &view) != dt::Result::Success ||
		    view.row == nullptr || view.rowSize != SkillsRowSize || At<uint16_t>(view.row, 0) != ReviveSkillId) {
			valid = false;
			break;
		}
		const rv::Route route = ReadRoute(view.row);
		rows[i] = const_cast<void*>(view.row);
		needs[i] = rv::SameRoute(route, rv::NativeRoute);
		if (!needs[i] && !rv::SameRoute(route, rv::EliteRoute)) {
			plog::Warn("revive overhaul: Revive route in bank %d is %u/%d/%d/%d/%d, not D2R's: elite revives off", i, route.selectProc,
			           route.srvSt, route.srvDo, route.cltSt, route.cltDo);
			valid = false;
			break;
		}
		++i;
	}
	int written = 0;
	for (int j = 0; valid && j < 3; ++j) {
		if (needs[j]) {
			valid = WriteRoute(rows[j], rv::EliteRoute);
			written += valid ? 1 : 0;
		}
	}
	if (!valid) {
		for (int j = 0; j < 3; ++j) {
			if (rows[j] != nullptr && needs[j]) {
				(void)WriteRoute(rows[j], rv::NativeRoute);
			}
		}
		plog::Warn("revive overhaul: elite Revive route not set");
		return;
	}
	g_routes += static_cast<uint32_t>(written);
	g_routeReady.store(true, std::memory_order_release);
	plog::Info("revive overhaul: elite Revive route on (%d rows set)", written);
}

// The unit's right skill: its skill id and owner id; false without one
auto RightSkill(Unit* unit, int32_t* skill, int32_t* ownerGuid) noexcept -> bool {
	void* current = g_rightSkill(unit);
	const uint8_t* record = current != nullptr ? At<const uint8_t*>(current, SkillRecord) : nullptr;
	if (record == nullptr) {
		return false;
	}
	*skill = At<int16_t>(record, 0);
	*ownerGuid = At<int32_t>(current, SkillOwnerGuid);
	return true;
}

auto Callee(uint64_t base, uint64_t site) noexcept -> uint64_t {
	int32_t rel = 0;
	std::memcpy(&rel, reinterpret_cast<const void*>(base + site + 1), sizeof(rel));
	return base + site + 5 + static_cast<int64_t>(rel);
}

auto Find(uint64_t base, const char* pattern, uint32_t at, uint64_t* address) noexcept -> bool {
	uint64_t rva = 0;
	if (sigscan::ScanUnique(base, pattern, 0, &rva) != 1) {
		return false;
	}
	*address = at == UINT32_MAX ? base + rva : Callee(base, rva + at);
	return true;
}

void ReviveCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size,
	              "revive overhaul: scatters stopped %u, catch-ups %u, follows %u; elite admits %u, client elites %u, routes set %u; "
	              "auras kept %u, conflicts %u",
	              g_scatters.load(), g_catchUps.load(), g_follows.load(), g_eliteAdmits.load(), g_clientElites.load(), g_routes.load(),
	              g_auraKept.load(), g_auraConflicts.load());
}

parts::CountersReg g_counters(160, ReviveCounters);

auto SetUpFollow(const D2RL::PluginContext* context) noexcept -> bool {
	if (d2r::sig::UnitHasState.state != sigscan::State::Ok || !leash::Find(context->exeBase, &g_leash)) {
		return false;
	}
	g_hasState = d2r::Engine<HasStateFn>(d2r::sig::UnitHasState);
	// All three or none: the velocity and walk redirects read the policy the distance redirect sets
	uint64_t originals[3] = {};
	if (!RedirectCall(context, StepPattern, StepVelocityAt, reinterpret_cast<uint64_t>(&StepVelocity), &originals[1])) {
		return false;
	}
	g_velocity = reinterpret_cast<VelocityFn>(originals[1]);
	if (!RedirectCall(context, StepPattern, StepWalkAt, reinterpret_cast<uint64_t>(&StepWalk), &originals[2])) {
		return false;  // the velocity redirect alone changes nothing: t_stepMonster stays null
	}
	g_walk = reinterpret_cast<WalkFn>(originals[2]);
	if (!RedirectCall(context, StepPattern, StepDistanceAt, reinterpret_cast<uint64_t>(&StepDistance), &originals[0])) {
		return false;
	}
	g_distance = reinterpret_cast<DistanceFn>(originals[0]);
	return true;
}

auto SetUpElite(const D2RL::PluginContext* context) noexcept -> const char* {
	const uint64_t base = context->exeBase;
	uint64_t switchAi = 0, typeFlag = 0, umods = 0, monStats2 = 0, corpse = 0;
	if (d2r::sig::UnitDead.state != sigscan::State::Ok || !Find(base, SwitchAiPattern, UINT32_MAX, &switchAi) ||
	    !Find(base, TypeFlagPattern, UINT32_MAX, &typeFlag) || !Find(base, UModsPattern, UINT32_MAX, &umods) ||
	    !Find(base, MonStats2Pattern, UINT32_MAX, &monStats2) || !Find(base, CorpsePattern, UINT32_MAX, &corpse)) {
		return "callee signature";
	}
	g_unitDead = d2r::Engine<UnitDeadFn>(d2r::sig::UnitDead);
	g_switchAi = reinterpret_cast<SwitchAiFn>(switchAi);
	g_typeFlag = reinterpret_cast<TypeFlagFn>(typeFlag);
	g_umods = reinterpret_cast<UModsFn>(umods);
	g_monStats2 = reinterpret_cast<MonStats2Fn>(monStats2);
	g_corpse = reinterpret_cast<CorpseFn>(corpse);
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                          .callback = RouteRevive};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceRequiredSize) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		return "table or lifecycle service";
	}
	uint64_t clientOriginal = 0;
	if (!RedirectCall(context, ClientGatePattern, ClientGateAt, reinterpret_cast<uint64_t>(&ClientSwitchAi), &clientOriginal)) {
		return "client selector call";
	}
	g_clientSwitchAi = reinterpret_cast<SwitchAiFn>(clientOriginal);
	if (!sigscan::HookBySignature(context, "ReviveValidate", ValidatePattern, 0, ValidateEntry, sizeof(ValidateEntry), &Validate,
	                              &g_validate)) {
		return "server validator hook";  // the client redirect alone admits nothing: g_routeReady stays false
	}
	// Last: the route only turns on once both checks are in
	if (lifecycle->registerDataTablesLoadedListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		return "table listener";
	}
	return nullptr;
}

auto SetUpAura(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t auraStart = 0, rightSkill = 0;
	if (g_umods == nullptr || !Find(context->exeBase, AuraStartPattern, UINT32_MAX, &auraStart) ||
	    !Find(context->exeBase, RightSkillCallPattern, RightSkillCallAt, &rightSkill)) {
		return false;
	}
	g_auraStart = reinterpret_cast<AuraStartFn>(auraStart);
	g_rightSkill = reinterpret_cast<RightSkillFn>(rightSkill);
	return true;
}

// Elite revives that come back (#1116): needs the elite and aura parts, D2R's umod applier and its add skill
auto SetUpKeep(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t apply = 0, addSkill = 0;
	if (!g_eliteOn.load(std::memory_order_acquire) || !g_auraOn.load(std::memory_order_acquire) ||
	    d2r::sig::UnitSkillLevel.state != sigscan::State::Ok || !Find(context->exeBase, ApplyUModsPattern, UINT32_MAX, &apply) ||
	    !Find(context->exeBase, AddSkillCallPattern, AddSkillCallAt, &addSkill)) {
		return false;
	}
	g_applyUMods = reinterpret_cast<ApplyUModsFn>(apply);
	g_addSkill = reinterpret_cast<AddSkillFn>(addSkill);
	return true;
}

}  // namespace

namespace pd2rx::revive {

auto CaptureAura(void* target) noexcept -> AuraSnapshot {
	auto* unit = static_cast<Unit*>(target);
	AuraSnapshot snapshot;
	if (!g_auraOn.load(std::memory_order_acquire) || unit == nullptr || At<int32_t>(unit, d2r::rva::UnitType) != UnitTypeMonster ||
	    !g_typeFlag(unit, EliteMask) || !HasAuraEnchanted(g_umods(unit))) {
		return snapshot;
	}
	int32_t skill = 0, ownerGuid = -1;
	if (RightSkill(unit, &skill, &ownerGuid) && skill > 0) {
		snapshot = {skill, ownerGuid};
	}
	return snapshot;
}

void RestoreAura(void* target, const AuraSnapshot& snapshot) noexcept {
	auto* unit = static_cast<Unit*>(target);
	if (unit == nullptr || snapshot.skill <= 0 || !g_auraOn.load(std::memory_order_acquire)) {
		return;
	}
	int32_t skill = 0, ownerGuid = -1;
	const bool has = RightSkill(unit, &skill, &ownerGuid);
	switch (ChooseAuraAction(snapshot, has, skill, ownerGuid)) {
	case AuraAction::Restore: {
		g_auraStart(unit, 0, snapshot.skill, snapshot.ownerGuid);
		const uint32_t total = ++g_auraKept;
		if (total <= MaxLogs) {
			plog::Info("revive overhaul: aura kept skill=%d classId=%d total=%u", snapshot.skill, At<int32_t>(unit, d2r::rva::UnitClassId),
			           total);
		}
		break;
	}
	case AuraAction::Conflict: {
		const uint32_t total = ++g_auraConflicts;
		if (total <= MaxLogs) {
			plog::Info("revive overhaul: aura skill=%d not restarted, right skill is now %d total=%u", snapshot.skill, skill, total);
		}
		break;
	}
	case AuraAction::None:
		break;
	}
}

auto ReadElite(void* monster, persist::Elite* out) noexcept -> bool {
	auto* unit = static_cast<Unit*>(monster);
	*out = {};
	if (!g_keepOn.load(std::memory_order_acquire) || unit == nullptr || At<int32_t>(unit, d2r::rva::UnitType) != UnitTypeMonster ||
	    !g_typeFlag(unit, EliteMask)) {
		return false;
	}
	const auto* data = At<const uint8_t*>(unit, d2r::rva::UnitData);
	const uint8_t* umods = g_umods(unit);
	if (data == nullptr) {
		return false;
	}
	out->typeFlags = At<uint16_t>(data, MonDataTypeFlags);
	out->nameSeed = At<uint16_t>(data, MonDataNameSeed);
	out->superUnique = At<uint16_t>(data, MonDataSuperUnique);
	for (size_t i = 0; umods != nullptr && i < persist::MaxUMods && umods[i] != 0; ++i) {
		out->umods[i] = umods[i];
	}
	int32_t skill = 0, ownerGuid = NoOwner;
	if (persist::HasUMod(*out, persist::AuraEnchanted) && RightSkill(unit, &skill, &ownerGuid) && skill > 0 && skill <= persist::MaxAuraSkill) {
		const int32_t level = d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(unit, g_rightSkill(unit), 1);
		if (level >= 1 && level <= persist::MaxLevel) {
			out->auraSkill = skill;
			out->auraLevel = level;
		}
	}
	return persist::ValidElite(*out);
}

auto MakeElite(void* monster, const persist::Elite& elite) noexcept -> bool {
	auto* unit = static_cast<Unit*>(monster);
	if (!g_keepOn.load(std::memory_order_acquire) || unit == nullptr || !persist::IsElite(elite) || !persist::ValidElite(elite) ||
	    At<int32_t>(unit, d2r::rva::UnitType) != UnitTypeMonster) {
		return false;
	}
	auto* data = At<uint8_t*>(unit, d2r::rva::UnitData);
	auto* umods = const_cast<uint8_t*>(g_umods(unit));
	if (data == nullptr || umods == nullptr) {
		return false;
	}
	std::memcpy(data + MonDataTypeFlags, &elite.typeFlags, sizeof(uint16_t));
	std::memcpy(data + MonDataNameSeed, &elite.nameSeed, sizeof(uint16_t));
	std::memcpy(data + MonDataSuperUnique, &elite.superUnique, sizeof(uint16_t));
	// D2R's umod inits run for every kept umod but Aura Enchanted: its init (the loader's) would pick an aura, and the kept
	// one is given back below instead. The full list is written after, without the Revive's own last umod 21, which the
	// Revive that raises this monster appends again.
	const size_t count = persist::RemadeUModCount(elite);
	size_t n = 0;
	for (size_t i = 0; i < persist::MaxUMods; ++i) {
		umods[i] = 0;
	}
	for (size_t i = 0; i < count; ++i) {
		if (elite.umods[i] != persist::AuraEnchanted) {
			umods[n++] = elite.umods[i];
		}
	}
	g_applyUMods(unit);
	for (size_t i = 0; i < persist::MaxUMods; ++i) {
		umods[i] = i < count ? elite.umods[i] : 0;
	}
	// The kept aura as the monster's right skill, running: SrvDoRevive's CaptureAura then reads it and RestoreAura starts
	// it again after the revive, as for an Aura Enchanted corpse (#849)
	if (elite.auraSkill > 0) {
		g_addSkill(unit, elite.auraSkill, elite.auraLevel, 0, "revive_overhaul.cpp", __LINE__);
		g_auraStart(unit, 0, elite.auraSkill, NoOwner);
		int32_t skill = 0, ownerGuid = NoOwner;
		return RightSkill(unit, &skill, &ownerGuid) && skill == elite.auraSkill;
	}
	return true;
}

auto WhyNotRaisable(void* game, const persist::Kept& kept) noexcept -> const char* {
	namespace dt = D2RL::DataTables;
	auto* host = static_cast<Game*>(game);
	if (host == nullptr || d2r::sig::MonStatsRecord.state != sigscan::State::Ok || !g_eliteOn.load(std::memory_order_acquire)) {
		return "the host cannot check it";
	}
	const uint32_t flag = d2r::DataFlag(host);
	const auto table = [flag](dt::TableId id, dt::TableView* view) {
		*view = {.structSize = dt::TableViewSize};
		return g_tables->getTable(g_context, static_cast<dt::Bank>(flag), id, view) == dt::Result::Success && view->rows != nullptr;
	};
	dt::TableView monsters, superUniques, umods, levels;
	if (!table(dt::TableId::MonStats, &monsters) || !table(dt::TableId::SuperUniques, &superUniques) ||
	    !table(dt::TableId::MonUMod, &umods) || !table(dt::TableId::MonLvl, &levels) || superUniques.rowSize < SuperUniqueClass + sizeof(int32_t)) {
		return "the host cannot check it";
	}
	RaiseFacts facts {.umodRows = umods.rowCount, .levelRows = levels.rowCount};
	// D2R's row lookups assert on a class past the table's end
	if (kept.classId >= 0 && static_cast<uint32_t>(kept.classId) < monsters.rowCount) {
		const auto* mon = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(flag, kept.classId);
		const uint8_t* mon2 = g_monStats2(static_cast<uint8_t>(flag), kept.classId);
		if (mon != nullptr && mon2 != nullptr) {
			facts.known = true;
			facts.monFlags = At<uint32_t>(mon, d2r::rva::MonFlags);
			facts.stats2Flags4 = mon2[4];
			facts.stats2Flags5 = mon2[5];
			facts.modes = mon2[MonStats2Modes];
		}
	}
	if (kept.elite.superUnique < superUniques.rowCount) {
		const auto* row = static_cast<const uint8_t*>(superUniques.rows) + size_t {kept.elite.superUnique} * superUniques.rowSize;
		facts.superUniqueClass = At<int32_t>(row, SuperUniqueClass);
	}
	return WhyNotRaisable(kept, facts);
}

}  // namespace pd2rx::revive

auto InstallReviveOverhaul(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	g_context = context;
	const bool follow = SetUpFollow(context);
	g_followOn.store(follow, std::memory_order_release);
	const char* eliteWhy = SetUpElite(context);
	g_eliteOn.store(eliteWhy == nullptr, std::memory_order_release);
	const bool aura = SetUpAura(context);
	g_auraOn.store(aura, std::memory_order_release);
	const bool keep = SetUpKeep(context);
	g_keepOn.store(keep, std::memory_order_release);
	plog::Info("revive overhaul: follow %s, elite revives %s%s%s, aura keep %s, elite keep %s", follow ? "on" : "FAILED",
	           eliteWhy == nullptr ? "on" : "FAILED (", eliteWhy == nullptr ? "" : eliteWhy, eliteWhy == nullptr ? "" : ")",
	           aura ? "on" : "FAILED", keep ? "on" : "FAILED");
	std::snprintf(report, reportSize, "revive overhaul: follow%s, elite%s, aura%s, elite keep%s", follow ? "" : " FAILED",
	              eliteWhy == nullptr ? "" : " FAILED", aura ? "" : " FAILED", keep ? "" : " FAILED");
	return follow && eliteWhy == nullptr && aura && keep;
}

PD2R_RULE(InstallReviveOverhaul, 10040)
