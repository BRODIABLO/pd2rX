// Runs missile srvhit 50's debuff (#3611) against doubles of the loader's services.
#include "../core-rules/missile/target_debuff.cpp"
#include "sdk_functions_double.h"

#include <array>
#include <cstdlib>
#include <map>
#include <string>

namespace {
constexpr D2RL::UnitHandle Owner = 1, Target = 2;
constexpr int MissileRow = 5;
std::array<uint8_t, 0x400> gameBytes {}, missileBytes {}, ownerBytes {}, targetBytes {};
D2RL::GameFunctions::MissileCall call {};
units::UnitInfo target {};
int32_t stockResult = 2, resist = 0, length = 10, curses = 0;
int lists = 0;
bool refuse = false, noTable = false;
combat::TimedStateRequest request {};
std::map<int32_t, int32_t> put;
stats::StatListInfo held {};
uint32_t extended = 0;
uint64_t extendedList = 0;
std::map<std::string, int64_t> cells;
std::string asked;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Stock(Game*, Unit*, Unit*) noexcept -> int32_t { return stockResult; }

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	using Context = const D2RL::PluginContext*;
	static D2RL::CombatService fight {};
	static D2RL::DataTableService tables {};
	static D2RL::SkillService skills {};
	static D2RL::StatService statistics {};
	static D2RL::UnitService unit {};
	fight.serviceSize = D2RL::CombatServiceSize;
	fight.serviceVersion = D2RL::CombatService::AbiVersion;
	fight.applyTimedState = [](Context, const combat::TimedStateRequest* r, combat::TimedStateResult* result) noexcept {
		request = *r;
		++lists;
		result->listId = refuse ? 0 : 99;
		for (uint32_t i = 0; !refuse && i < r->statCount; ++i) {
			put[static_cast<int32_t>(r->stats[i].statId)] = r->stats[i].value;
		}
		return combat::Result::Success;
	};
	fight.setTimedStateExpiry = [](Context, D2RL::UnitHandle, uint64_t list, uint32_t frames) noexcept {
		extendedList = list;
		extended = frames;
		return combat::Result::Success;
	};
	tables.serviceSize = sizeof(tables);
	tables.serviceVersion = D2RL::DataTableService::AbiVersion;
	tables.getRow = [](Context, dt::Bank, dt::TableId table, uint32_t index, dt::RowView* row) noexcept {
		row->tableId = table;
		row->rowIndex = index;
		const bool known = table == dt::TableId::Missiles ? index == MissileRow : table == dt::TableId::Skills ? index == 230 : index == 268;
		return known && !noTable ? dt::Result::Success : dt::Result::NotFound;
	};
	tables.getColumnInfo = [](Context, dt::TableId table, const char* name, dt::ColumnInfo* info) noexcept {
		info->tableId = table;
		info->type = table == dt::TableId::States ? dt::ColumnType::Bit : dt::ColumnType::Link16;
		asked = name;
		return dt::Result::Success;
	};
	tables.readColumn = [](Context, const dt::RowView* row, const dt::ColumnInfo* info, dt::ColumnValue* value) noexcept {
		const auto cell = cells.find(asked);
		value->integer = cell != cells.end() ? cell->second : 0xffff;  // an empty link, widened without its sign
		return row->tableId == info->tableId && value->type == info->type ? dt::Result::Success : dt::Result::TypeMismatch;
	};
	skills.serviceSize = sizeof(skills);
	skills.serviceVersion = D2RL::SkillService::AbiVersion;
	skills.evaluateSkillCalc = [](Context, D2RL::UnitHandle unitHandle, uint32_t skill, int32_t level, D2RL::Skills::SkillCalcField field, int32_t* value) noexcept {
		Check(unitHandle == Owner && skill == 230 && level == 20, "calcs run on the owner at the missile's level");
		*value = field == D2RL::Skills::SkillCalcField::AuraLenCalc ? length : field == D2RL::Skills::SkillCalcField::AuraStatCalc1 ? -25 : -9;
		return D2RL::Units::Result::Success;
	};
	statistics.serviceSize = sizeof(statistics);
	statistics.serviceVersion = D2RL::StatService::AbiVersion;
	statistics.readStat = [](Context, D2RL::UnitHandle unitHandle, uint32_t, uint32_t, stats::ValueKind, int32_t* value) noexcept {
		*value = unitHandle == Target ? resist : 0;
		return stats::Result::Success;
	};
	statistics.getStateInfo = [](Context, D2RL::UnitHandle, uint32_t, stats::StatListInfo* info) noexcept {
		*info = held;
		return held.listId != 0 ? stats::Result::Success : stats::Result::NotFound;
	};
	unit.serviceSize = D2RL::UnitServiceSize;
	unit.serviceVersion = D2RL::UnitService::AbiVersion;
	unit.getUnitInfo = [](Context, D2RL::UnitHandle, units::UnitInfo* info) noexcept {
		*info = target;
		return units::Result::Success;
	};
	switch (id) {
	case D2RL::ServiceId::Combat: *service = &fight; break;
	case D2RL::DataTableService::Id: *service = &tables; break;
	case D2RL::SkillService::Id: *service = &skills; break;
	case D2RL::StatService::Id: *service = &statistics; break;
	default: *service = &unit; break;
	}
	return D2RL::ServiceQueryResult::Success;
}

auto Hit() noexcept -> int32_t {
	lists = 0;
	curses = 0;
	extended = 0;
	put.clear();
	return SrvHitDebuff(reinterpret_cast<Game*>(gameBytes.data()), reinterpret_cast<Unit*>(missileBytes.data()),
	                    reinterpret_cast<Unit*>(targetBytes.data()));
}
}  // namespace

auto SkillCurse(d2r::Game*, d2r::Unit* caster, d2r::Unit* cursed, int32_t skillId, int32_t level) noexcept -> void {
	Check(caster == reinterpret_cast<Unit*>(ownerBytes.data()) && cursed == reinterpret_cast<Unit*>(targetBytes.data()) && skillId == 230 && level == 20,
	      "a curse gets the owner, target, skill and level");
	++curses;
}

int main() {
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	const char* why = Install(&context);
	Check(why != nullptr && std::strcmp(why, "srvhit 50 refused") == 0, "every service is there; a refused slot is reported");
	g_stock = Stock;
	const int32_t missileClass = MissileRow;
	std::memcpy(missileBytes.data() + d2r::rva::UnitClassId, &missileClass, sizeof(missileClass));
	call = {.structSize = sizeof(call), .owner = Owner, .level = 20, .targetUnit = Target,
	        .nativeOwner = reinterpret_cast<D2RL::Native::Unit*>(ownerBytes.data())};
	sdk_functions::g_hostMissileHit = &call;
	target.identity.type = D2RL::Lifecycle::UnitType::Monster;
	target.identity.classId = 1;
	cells = {{"Skill", 230}, {"auratargetstate", 268}, {"curse", 0}, {"aurastat1", 43}, {"aurastat3", 7}};  // aurastat2 is a gap

	Check(Hit() == 2 && lists == 1 && put == std::map<int32_t, int32_t> {{43, -25}, {7, -9}}, "a hit puts the aura stats, past a gap");
	Check(request.source == Owner && request.unit == Target && request.stateId == 268 && request.skillId == 230 && request.duration == 10 &&
	          request.level == 20,
	      "the state is the owner's, for auralencalc frames");
	resist = 100;
	Check(Hit() == 2 && put[43] == -12 && put[7] == -9, "an immune monster's resist is lowered by half");
	target.identity.classId = static_cast<uint32_t>(*std::begin(HirelingClasses));
	Check(Hit() == 2 && put[43] == -25, "a hireling's is not halved");
	target.identity.type = D2RL::Lifecycle::UnitType::Player;
	target.identity.classId = 1;
	Check(Hit() == 2 && put[43] == -25, "a player's is not halved");
	target.identity.type = D2RL::Lifecycle::UnitType::Monster;
	held = {.structSize = stats::StatListInfoSize, .flags = stats::ListHasSourceSkill, .sourceSkillId = 230, .sourceSkillLevel = 20, .listId = 99};
	Check(Hit() == 2 && lists == 0 && extended == 10 && extendedList == 99, "a refresh lasts longer and keeps the first hit's values");
	held.sourceSkillLevel = 19;
	Check(Hit() == 2 && lists == 1 && extended == 0, "another level is a new application");
	held = {};
	refuse = true;
	Check(Hit() == 2 && put.empty(), "a refused state is no failure of the hit");
	refuse = false;
	for (const int32_t result : {0, 1}) {
		stockResult = result;
		Check(Hit() == result && lists == 0, "D2R's miss stays a miss");
	}
	stockResult = 2;
	length = 0;
	Check(Hit() == 2 && lists == 0, "no length, no state");
	length = 10;
	cells["curse"] = 1;
	Check(Hit() == 2 && curses == 1 && lists == 0, "a curse state goes through the curse rules");
	cells["curse"] = 0;
	cells.erase("aurastat1");
	Check(Hit() == 2 && lists == 0, "no aurastat1, no state (PD2)");
	cells["aurastat1"] = 43;
	cells.erase("Skill");
	Check(Hit() == 2 && lists == 0, "a missile without a Skill hits as in D2R");
	cells["Skill"] = 230;
	noTable = true;
	Check(Hit() == 2 && lists == 0, "without the tables the hit stays D2R's");
	noTable = false;
	call.owner = D2RL::InvalidUnitHandle;
	Check(Hit() == 0 && lists == 0, "no owner, no hit (PD2)");
}
