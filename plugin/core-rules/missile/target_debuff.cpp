// Missile srvhit 50 puts its Skill's debuff on the unit it hits (#3611): Arctic Blast, Inferno and Poison Creeper lower
// a resist, Uber Madawc's axes put Amplify Damage and an open wound.
//
// ProjectDiablo.dll 0x103a8170 keeps 1.13c's age test (sHitPar1), then calls 0x1036cc00 (game, owner, target, the
// missile row's Skill, the missile's level, 0, 1): auratargetstate for auralencalc frames with aurastat1-6, through the
// timed-state helper 0x1036c990 / 0x1036d840. D2R 95032's srvhit 50 (0x4614a0) is 1.13c's: the age test, then 2 (the
// hit counts) or 0. PluginSDK 0.6.0 does the rest: GameFunction runs ours for the rows that name 50 and names the owner
// and level (sdk_functions.h), DataTable reads the rows, Skill runs the calcs and Combat puts the timed state.
// A curse state goes through SkillCurse, whose curse limit and curse resistance every pd2rX curse shares.
#include "shared.h"

#include "../item_rules.h"        // SkillCurse
#include "../skill/common.h"      // ImmuneHalved
#include "../sdk_functions/sdk_functions.h"
#include "../skill/registry.h"
#include "log.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

namespace combat = D2RL::Combat;
namespace dt = D2RL::DataTables;
namespace stats = D2RL::Stats;
namespace units = D2RL::Units;

constexpr int DebuffSlot = 50;
constexpr int32_t HitCounts = 2;  // srvhit's result that deals the missile's damage
constexpr const char* AuraStat[pd2r::skills::AuraStats] = {"aurastat1", "aurastat2", "aurastat3", "aurastat4", "aurastat5", "aurastat6"};

MissileSrvHitFn g_stock = nullptr;
const D2RL::PluginContext* g_context = nullptr;
const D2RL::CombatService* g_combat = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
const D2RL::SkillService* g_skills = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::UnitService* g_units = nullptr;
bool g_failed = false;       // host game thread only, as g_logged
int g_logged = 0;
constexpr int LogLimit = 8;  // a line costs a disk flush on the game thread

void Failed(const char* what, int32_t row) noexcept {
	if (!g_failed) {
		g_failed = true;
		plog::Error("target debuff: the SDK gave no %s (%d), so a hit puts no debuff; logged once", what, row);
	}
}

// One 16-bit or one-bit cell of a compiled row; false when the service does not give it
auto Cell(const dt::RowView& row, dt::TableId table, const char* name, int32_t* out) noexcept -> bool {
	dt::ColumnInfo column {.structSize = dt::ColumnInfoSize};
	if (g_tables->getColumnInfo(g_context, table, name, &column) != dt::Result::Success) {
		Failed(name, static_cast<int32_t>(row.rowIndex));
		return false;
	}
	dt::ColumnValue value {.structSize = dt::ColumnValueSize, .type = column.type};
	if (g_tables->readColumn(g_context, &row, &column, &value) != dt::Result::Success) {
		Failed(name, static_cast<int32_t>(row.rowIndex));
		return false;
	}
	*out = static_cast<int16_t>(value.integer);  // an empty link is -1, whichever way the service widens it
	return true;
}

auto TableRow(dt::Bank bank, dt::TableId table, int32_t index, dt::RowView* row) noexcept -> bool {
	*row = {.structSize = dt::RowViewSize};
	return index >= 0 && g_tables->getRow(g_context, bank, table, static_cast<uint32_t>(index), row) == dt::Result::Success;
}

auto Calc(D2RL::UnitHandle owner, int32_t skillId, int32_t level, D2RL::Skills::SkillCalcField field, int32_t* out) noexcept -> bool {
	if (g_skills->evaluateSkillCalc(g_context, owner, static_cast<uint32_t>(skillId), level, field, out) !=
	    D2RL::Units::Result::Success) {
		Failed("skill calc", skillId);
		return false;
	}
	return true;
}

// `value` as PD2 puts it on the target: a resist cut is halved on a monster, no hireling, at 100 or more
auto OnTarget(const units::UnitInfo& target, D2RL::UnitHandle handle, int32_t stat, int32_t value) noexcept -> int32_t {
	const bool monster = target.identity.type != D2RL::Lifecycle::UnitType::Player &&
	                     std::find(std::begin(HirelingClasses), std::end(HirelingClasses),
	                               static_cast<int32_t>(target.identity.classId)) == std::end(HirelingClasses);
	int32_t current = 0;
	if (g_stats->readStat(g_context, handle, static_cast<uint32_t>(stat), 0, stats::ValueKind::Effective, &current) !=
	    stats::Result::Success) {
		Failed("stat", stat);
	}
	return pd2r::skills::ImmuneHalved(value, stat, monster, current);
}

void PutDebuff(const D2RL::GameFunctions::MissileCall& call, Game* game, Unit* missile, Unit* hit) noexcept {
	using Field = D2RL::Skills::SkillCalcField;
	units::UnitInfo target {.structSize = units::UnitInfoSize};
	if (g_units->getUnitInfo(g_context, call.targetUnit, &target) != units::Result::Success) {
		return;  // the target left
	}
	dt::RowView missileRow {}, skill {}, stateRow {};
	int32_t skillId = -1, state = 0, firstStat = -1, curse = 0;
	if (!TableRow(target.bank, dt::TableId::Missiles, At<int32_t>(missile, d2r::rva::UnitClassId), &missileRow) ||
	    !Cell(missileRow, dt::TableId::Missiles, "Skill", &skillId) ||
	    !TableRow(target.bank, dt::TableId::Skills, skillId, &skill) ||
	    !Cell(skill, dt::TableId::Skills, "auratargetstate", &state) || !Cell(skill, dt::TableId::Skills, AuraStat[0], &firstStat) ||
	    state <= 0 || firstStat < 0) {  // PD2 puts no state without aurastat1
		return;
	}
	if (!TableRow(target.bank, dt::TableId::States, state, &stateRow) || !Cell(stateRow, dt::TableId::States, "curse", &curse)) {
		return;
	}
	if (curse != 0) {
		SkillCurse(game, reinterpret_cast<Unit*>(call.nativeOwner), hit, skillId, call.level);
		return;
	}
	int32_t frames = 0;
	if (!Calc(call.owner, skillId, call.level, Field::AuraLenCalc, &frames) || frames <= 0) {
		return;
	}
	// The same skill and level again only lasts longer: the first hit's values stay. Read now, an immune monster's resist
	// already holds the cut, so the values would no longer be halved.
	stats::StatListInfo held {.structSize = stats::StatListInfoSize};
	if (g_stats->getStateInfo(g_context, call.targetUnit, static_cast<uint32_t>(state), &held) == stats::Result::Success &&
	    (held.flags & stats::ListHasSourceSkill) != 0 && held.sourceSkillId == static_cast<uint32_t>(skillId) &&
	    held.sourceSkillLevel == static_cast<uint32_t>(call.level) &&
	    g_combat->setTimedStateExpiry(g_context, call.targetUnit, held.listId, static_cast<uint32_t>(frames)) == combat::Result::Success) {
		return;
	}
	combat::TimedStateRequest request {.structSize = combat::TimedStateRequestSize,
	                                   .unit = call.targetUnit,
	                                   .source = call.owner,
	                                   .stateId = static_cast<uint32_t>(state),
	                                   .skillId = static_cast<uint32_t>(skillId),
	                                   .level = call.level,
	                                   .duration = frames};
	for (uint32_t i = 0; i < std::size(AuraStat); ++i) {
		int32_t stat = -1, value = 0;
		if (!Cell(skill, dt::TableId::Skills, AuraStat[i], &stat)) {
			return;
		}
		if (stat < 0) {
			continue;
		}
		if (!Calc(call.owner, skillId, call.level, static_cast<Field>(static_cast<uint32_t>(Field::AuraStatCalc1) + i), &value)) {
			return;
		}
		request.stats[request.statCount++] = {.statId = static_cast<uint32_t>(stat), .value = OnTarget(target, call.targetUnit, stat, value)};
	}
	combat::TimedStateResult result {.structSize = combat::TimedStateResultSize};
	const auto put = g_combat->applyTimedState(g_context, &request, &result);
	if (g_logged < LogLimit) {
		++g_logged;
		plog::Info("target debuff: skill %d level %d, state %d for %d frames, stat %u %d%s (result %u)", skillId, call.level, state, frames,
		           request.stats[0].statId, request.stats[0].value, result.listId != 0 ? "" : ", refused", static_cast<unsigned>(put));
	}
}

auto SrvHitDebuff(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	const D2RL::GameFunctions::MissileCall* call = sdk_functions::HostMissileHitCall();
	const int32_t result = g_stock(game, missile, hit);
	if (result != HitCounts) {
		return result;
	}
	if (call == nullptr || call->owner == D2RL::InvalidUnitHandle || call->nativeOwner == nullptr) {
		return 0;  // as PD2: no hit without an owner
	}
	PutDebuff(*call, game, missile, hit);
	return result;
}

// Null when srvhit 50 is ours, else why not
auto Install(const D2RL::PluginContext* context) noexcept -> const char* {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	g_context = context;
	if (context->QueryService(&g_combat) != Ok || !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceSetTimedStateExpiryFieldEnd)) {
		return "no timed state service";
	}
	if (context->QueryService(&g_tables) != Ok || !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceWriteColumnFieldEnd)) {
		return "no data table service";
	}
	if (context->QueryService(&g_skills) != Ok || !D2RL::HasSkillServiceField(g_skills, D2RL::SkillServiceEvaluateSkillCalcFieldEnd)) {
		return "no skill service";
	}
	if (context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceGetStateInfoFieldEnd)) {
		return "no stat service";
	}
	if (context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd)) {
		return "no unit service";
	}
	return d2r::sig::MissileSrvHitTable.state == sigscan::State::Ok &&
	               sdk_functions::Wrap<MissileSrvHitFn>(d2r::sig::MissileSrvHitTable, DebuffSlot, g_stock, &SrvHitDebuff)
	           ? nullptr
	           : "srvhit 50 refused";
}

}  // namespace

auto InstallTargetDebuff(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Install(context);
	if (why != nullptr) {
		plog::Error("target debuff FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; missile target debuff%s", why == nullptr ? "" : " FAILED");
	}
	return why == nullptr;
}

PD2R_RULE(InstallTargetDebuff, 710)
