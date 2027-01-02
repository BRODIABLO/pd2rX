// The ring a monster fires when it dies under a debuff (BRODIABLO/Diablo#2166): Arctic Blast's ice nova.
//
// ProjectDiablo.dll 0x103796c0 runs first in a monster's death (0x1037a3a0) and is an either / or: a monster that holds
// poison_strike fires the poison ring only, else one that holds arcticblast_debuff fires skill 230's srvmissileb, Param4 of
// them, every (64 / count)th of D2's 64 directions, from the debuff's source at the debuff's level. Nobody asks who killed it.
// Damage: PD2 rolls the skill's cold once and takes x Param6 / 128 (6x), but its ring 0x1036d2c0 never reads that value, so
// its missiles deal the skill's 1x. pd2rX deals the 6x that Param6 and the tooltip state (Vincent, 2027-01-01; a deliberate
// difference, docs/deviations). The cold length is the skill's own, not scaled.
//
// PluginSDK 0.6.0: Combat's killed notice comes before the death effects, while the states are still there; Stat names the
// debuff's source, skill and level; Combat makes the missiles. The override replaces the cold the missile would roll itself, so
// synergies and mastery, which the roll below holds, count once. The killed notice covers a direct call of the game's kill
// function too: D2RCore routes the game's own calls of it through KillUnitWithDeathEvents. A timed state's end notice would come
// after the states are gone, so it could not tell which of the two debuffs wins.
// Next-hit delay: PD2 keys it by owner and missile row, D2R by cast id alone, and the SDK gives a missile its owner's current
// one. Arctic Blast's own missiles carry that too and would shield a neighbour, so each ring gets a cast id of its own.
#include "shared.h"

#include "../skill/registry.h"
#include "log.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/core_exports.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/reimplementation_exports.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {
namespace death_ring {

namespace combat = D2RL::Combat;
namespace dt = D2RL::DataTables;
namespace stats = D2RL::Stats;
namespace units = D2RL::Units;
namespace core = D2RL::Reimplementations;

constexpr uint32_t ArcticBlastDebuff = 268, PoisonStrike = 282;  // merged states.txt ids
constexpr int32_t Directions = 64;
constexpr double Reach = 32.0;    // tiles to the aim point: far enough to keep the directions apart
constexpr int32_t MaxLevel = 255;  // the SDK's highest missile level
constexpr int LogLimit = 8;        // a line costs a disk flush on the game thread

const D2RL::CombatService* g_combat = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::UnitService* g_units = nullptr;
core::GenerateUnitCastIdFn g_newCast = nullptr;
core::SetUnitCastIdFn g_setCast = nullptr;
combat::ListenerHandle g_listener {};
bool g_failed = false;  // host game thread only, as g_logged
int g_logged = 0;

// The cold of every missile of one ring, 8.8 fixed point
constexpr auto RingCold(int32_t rolled, int32_t param6) noexcept -> int32_t {
	return rolled <= 0 || param6 <= 0 ? 0 : static_cast<int32_t>(std::min<int64_t>(int64_t {rolled} * param6 / 128, INT32_MAX));
}
static_assert(RingCold(256, 768) == 1536 && RingCold(256, 0) == 0);

struct Roll {
	int32_t skill, level, cold, frames;
};

// The skill's cold and its length from the owner, with synergies and mastery
void __cdecl RollCold(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* owner, void* data) noexcept {
	auto* roll = static_cast<Roll*>(data);
	alignas(8) uint8_t block[0x180] {};  // as SkillPoison's
	d2r::Engine<void (*)(Unit*, void*, int32_t, int32_t) noexcept>(d2r::sig::ElementalDamage)(reinterpret_cast<Unit*>(owner), block, roll->skill,
	                                                                                          roll->level);
	roll->cold = At<int32_t>(block, d2r::rva::DmgCold);
	roll->frames = At<int32_t>(block, d2r::rva::DmgColdLength);
}

// One cast id for the whole ring: the first missile (0) asks for it
void __cdecl ShareCast(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* missile, void* data) noexcept {
	auto* cast = static_cast<uint32_t*>(data);
	*cast = *cast != 0 ? *cast : g_newCast(game);
	g_setCast(missile, *cast);
}

auto Cell(const D2RL::PluginContext* context, const dt::RowView& row, const char* name, int32_t* out) noexcept -> bool {
	dt::ColumnInfo column {.structSize = dt::ColumnInfoSize};
	if (g_tables->getColumnInfo(context, dt::TableId::Skills, name, &column) != dt::Result::Success) {
		return false;
	}
	dt::ColumnValue value {.structSize = dt::ColumnValueSize, .type = column.type};
	if (g_tables->readColumn(context, &row, &column, &value) != dt::Result::Success) {
		return false;
	}
	*out = static_cast<int32_t>(value.integer);
	return true;
}

auto Holds(const D2RL::PluginContext* context, D2RL::UnitHandle unit, uint32_t state, stats::StatListInfo* list) noexcept -> bool {
	*list = {.structSize = stats::StatListInfoSize};
	return g_stats->getStateInfo(context, unit, state, list) == stats::Result::Success;
}

void Ring(const D2RL::PluginContext* context, const units::UnitInfo& dying, const stats::StatListInfo& debuff) noexcept {
	const auto level = static_cast<int32_t>(std::min<uint32_t>(debuff.sourceSkillLevel, MaxLevel));
	D2RL::UnitHandle owner = D2RL::InvalidUnitHandle;
	if ((debuff.flags & stats::ListHasSourceSkill) == 0 || level <= 0 ||
	    g_units->handleFromIdentity(context, &debuff.source, &owner) != units::Result::Success) {
		return;  // as PD2: no level or no source, no ring
	}
	dt::RowView row {.structSize = dt::RowViewSize};
	int32_t missile = 0, count = 0, scale = 0;
	Roll roll {static_cast<int32_t>(debuff.sourceSkillId), level, 0, 0};
	if (g_tables->getRow(context, dying.bank, dt::TableId::Skills, debuff.sourceSkillId, &row) != dt::Result::Success ||
	    !Cell(context, row, "srvmissileb", &missile) || !Cell(context, row, "Param4", &count) || !Cell(context, row, "Param6", &scale) ||
	    g_units->withNativeUnit(context, owner, RollCold, &roll) != units::Result::Success) {
		if (!g_failed) {
			g_failed = true;
			plog::Warn("death ring: skill %d or its caster could not be read, so no ring; logged once", roll.skill);
		}
		return;
	}
	missile = static_cast<int16_t>(missile);  // an empty link is -1, whichever way the service widens it
	if (missile <= 0 || count <= 0) {
		return;
	}
	const int32_t cold = RingCold(roll.cold, scale);
	combat::MissileOverrides overrides {.structSize = combat::MissileOverridesSize,
	                                    .mask = combat::MissileOverrideCold | combat::MissileOverrideColdFrames};
	overrides.damage[static_cast<uint32_t>(combat::DamageType::Cold)] = {cold, cold};
	overrides.coldFrames = std::max(roll.frames, 0);
	combat::MissileRequest request {.structSize = combat::MissileRequestSize,
	                                .owner = owner,
	                                .targetUnit = D2RL::InvalidUnitHandle,
	                                .missileId = static_cast<uint32_t>(missile),
	                                .skillId = debuff.sourceSkillId,
	                                .level = level,
	                                .x = static_cast<int32_t>(dying.x),
	                                .y = static_cast<int32_t>(dying.y)};
	int made = 0;
	uint32_t cast = 0;
	combat::Result last = combat::Result::Success;
	for (int32_t i = 0; i < Directions; i += Directions / std::min(count, Directions)) {
		const double angle = i * 6.283185307179586 / Directions;
		request.targetX = request.x + static_cast<int32_t>(std::lround(std::cos(angle) * Reach));
		request.targetY = request.y + static_cast<int32_t>(std::lround(std::sin(angle) * Reach));
		D2RL::UnitHandle created = D2RL::InvalidUnitHandle;
		const auto result = g_combat->createMissileWithOverrides(context, &request, &overrides, &created);
		if (result != combat::Result::Success) {
			last = result;
			continue;
		}
		++made;
		(void)g_units->withNativeUnit(context, created, ShareCast, &cast);
	}
	if (g_logged < LogLimit) {
		++g_logged;
		plog::Info("death ring: %d of missile %d from skill %d level %d at %d,%d, cold %d/256 (rolled %d) for %d frames (result %u)", made, missile,
		           roll.skill, level, request.x, request.y, cold, roll.cold, overrides.coldFrames, static_cast<unsigned>(last));
	}
}

void __cdecl OnKilled(const D2RL::PluginContext* context, const combat::UnitKilledEvent* event, void*) noexcept {
	units::UnitInfo dying {.structSize = units::UnitInfoSize};
	if (g_units->getUnitInfo(context, event->unit, &dying) != units::Result::Success ||
	    dying.identity.type != D2RL::Lifecycle::UnitType::Monster) {
		return;
	}
	stats::StatListInfo held {};
	if (Holds(context, event->unit, PoisonStrike, &held)) {
		return;  // PD2 fires the poison ring here, and only that one: BRODIABLO/Diablo#2269
	}
	if (Holds(context, event->unit, ArcticBlastDebuff, &held)) {
		Ring(context, dying, held);
	}
}

// Null when the listener is on, else why not
auto Install(const D2RL::PluginContext* context) noexcept -> const char* {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	if (context->QueryService(&g_combat) != Ok ||
	    !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceCreateMissileWithOverridesFieldEnd)) {
		return "no missile override service";
	}
	if (context->QueryService(&g_tables) != Ok || !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceWriteColumnFieldEnd)) {
		return "no data table service";
	}
	if (context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceGetStateInfoFieldEnd)) {
		return "no stat service";
	}
	if (context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no unit service";
	}
	if (d2r::sig::ElementalDamage.state != sigscan::State::Ok) {
		return "ElementalDamage not found";
	}
	if (const auto module = GetModuleHandleA(D2RL::CoreExports::CoreDllName); g_newCast == nullptr && module != nullptr) {
		g_newCast = reinterpret_cast<core::GenerateUnitCastIdFn>(GetProcAddress(module, "GenerateUnitCastId"));
		g_setCast = reinterpret_cast<core::SetUnitCastIdFn>(GetProcAddress(module, "SetUnitCastId"));
	}
	if (g_newCast == nullptr || g_setCast == nullptr) {
		return "no cast id exports";
	}
	const combat::UnitKilledListener listener {.structSize = combat::UnitKilledListenerSize, .callback = OnKilled};
	return g_combat->registerUnitKilledListener(context, &listener, &g_listener) == combat::Result::Success ? nullptr : "listener refused";
}

}  // namespace death_ring
}  // namespace

auto InstallDeathRing(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = death_ring::Install(context);
	if (why != nullptr) {
		plog::Error("death ring FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; death ring%s", why == nullptr ? "" : " FAILED");
	}
	return why == nullptr;
}

PD2R_RULE(InstallDeathRing, 10220)
