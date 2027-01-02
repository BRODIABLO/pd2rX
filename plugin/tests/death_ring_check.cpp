// Runs the ring of a monster that dies under Arctic Blast's debuff (BRODIABLO/Diablo#2166) on doubles of the loader's services.
#include "../core-rules/missile/death_ring.cpp"

#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {
namespace ring = death_ring;
using Context = const D2RL::PluginContext*;
constexpr D2RL::UnitHandle Druid = 1, Victim = 2, Other = 3;
struct Made {
	ring::combat::MissileRequest request;
	ring::combat::MissileOverrides overrides;
};
std::vector<Made> made;
std::map<uint32_t, ring::stats::StatListInfo> states;
std::map<std::string, int64_t> cells;
std::string asked;
ring::units::UnitInfo victim {};
bool sourceGone = false;
std::vector<uint32_t> casts;
uint32_t lastCast = 40;
int rolls = 0, rolledSkill = 0, rolledLevel = 0, warnings = 0;
ring::combat::UnitKilledCallback killed = nullptr;
uint8_t unitBytes[0x400] {};

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
void Elemental(Unit*, void* block, int32_t skill, int32_t level) noexcept {
	++rolls;
	rolledSkill = skill;
	rolledLevel = level;
	*reinterpret_cast<int32_t*>(static_cast<uint8_t*>(block) + d2r::rva::DmgCold) = 1000;
	*reinterpret_cast<int32_t*>(static_cast<uint8_t*>(block) + d2r::rva::DmgColdLength) = 150;
}

auto Query(Context, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	static D2RL::CombatService fight {};
	static D2RL::DataTableService tables {};
	static D2RL::StatService statistics {};
	static D2RL::UnitService unit {};
	fight.serviceSize = D2RL::CombatServiceSize;
	fight.serviceVersion = D2RL::CombatService::AbiVersion;
	fight.registerUnitKilledListener = [](Context, const ring::combat::UnitKilledListener* l, ring::combat::ListenerHandle*) noexcept {
		killed = l->callback;
		return ring::combat::Result::Success;
	};
	fight.createMissileWithOverrides = [](Context, const ring::combat::MissileRequest* r, const ring::combat::MissileOverrides* o, D2RL::UnitHandle* unit) noexcept {
		made.push_back({*r, *o});
		*unit = 1000;
		return ring::combat::Result::Success;
	};
	tables.serviceSize = sizeof(tables);
	tables.serviceVersion = D2RL::DataTableService::AbiVersion;
	tables.getRow = [](Context, ring::dt::Bank, ring::dt::TableId table, uint32_t index, ring::dt::RowView*) noexcept {
		return table == ring::dt::TableId::Skills && index == 230 ? ring::dt::Result::Success : ring::dt::Result::NotFound;
	};
	tables.getColumnInfo = [](Context, ring::dt::TableId, const char* name, ring::dt::ColumnInfo*) noexcept {
		asked = name;
		return cells.count(name) != 0 ? ring::dt::Result::Success : ring::dt::Result::NotFound;
	};
	tables.readColumn = [](Context, const ring::dt::RowView*, const ring::dt::ColumnInfo*, ring::dt::ColumnValue* value) noexcept {
		value->integer = cells[asked];
		return ring::dt::Result::Success;
	};
	statistics.serviceSize = sizeof(statistics);
	statistics.serviceVersion = D2RL::StatService::AbiVersion;
	statistics.getStateInfo = [](Context, D2RL::UnitHandle handle, uint32_t state, ring::stats::StatListInfo* info) noexcept {
		const auto held = states.find(state);
		if (handle != Victim || held == states.end()) {
			return ring::stats::Result::NotFound;
		}
		*info = held->second;
		return ring::stats::Result::Success;
	};
	unit.serviceSize = D2RL::UnitServiceSize;
	unit.serviceVersion = D2RL::UnitService::AbiVersion;
	unit.getUnitInfo = [](Context, D2RL::UnitHandle, ring::units::UnitInfo* info) noexcept {
		*info = victim;
		return ring::units::Result::Success;
	};
	unit.handleFromIdentity = [](Context, const D2RL::Lifecycle::UnitIdentity* identity, D2RL::UnitHandle* handle) noexcept {
		*handle = Druid;
		return identity->id == 77 && !sourceGone ? ring::units::Result::Success : ring::units::Result::NotFound;
	};
	unit.withNativeUnit = [](Context context, D2RL::UnitHandle handle, auto callback, void* data) noexcept {
		Check(handle == Druid || handle == 1000, "only the caster and the ring's missiles are touched");
		callback(context, nullptr, reinterpret_cast<D2RL::Native::Unit*>(unitBytes), data);
		return ring::units::Result::Success;
	};
	switch (id) {
	case D2RL::ServiceId::Combat: *service = &fight; break;
	case D2RL::DataTableService::Id: *service = &tables; break;
	case D2RL::StatService::Id: *service = &statistics; break;
	default: *service = &unit; break;
	}
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logWarn = [](Context, const char*) noexcept { ++warnings; }, .queryService = Query};
const D2RL::PluginContext Plugin {.contextSize = D2RL::PluginContextSize, .api = &Api};

auto Kill(D2RL::UnitHandle killer) -> size_t {
	made.clear();
	casts.clear();
	rolls = 0;
	const ring::combat::UnitKilledEvent event {.structSize = sizeof(event), .unit = Victim, .killer = killer, .credit = killer};
	killed(&Plugin, &event, nullptr);
	return made.size();
}
auto Debuff() -> ring::stats::StatListInfo {
	ring::stats::StatListInfo list {.structSize = ring::stats::StatListInfoSize, .flags = ring::stats::ListHasSourceSkill,
	                                .sourceSkillId = 230, .sourceSkillLevel = 20};
	list.source.id = 77;
	return list;
}
}  // namespace

int main() {
	plog::Init(&Plugin, "death ring check");
	Check(ring::Install(&Plugin) != nullptr && killed == nullptr, "without the damage roll nothing is installed");
	d2r::sig::ElementalDamage.address = reinterpret_cast<uintptr_t>(&Elemental);
	d2r::sig::ElementalDamage.state = sigscan::State::Ok;
	Check(ring::Install(&Plugin) != nullptr && killed == nullptr, "without the cast id exports nothing is installed");
	ring::g_newCast = [](D2RL::Native::Game*) noexcept { return ++lastCast; };
	ring::g_setCast = [](D2RL::Native::Unit*, uint32_t cast) noexcept { casts.push_back(cast); };
	Check(ring::Install(&Plugin) == nullptr && killed != nullptr, "the killed listener is registered");
	victim.identity.type = D2RL::Lifecycle::UnitType::Monster;
	victim.x = 500;
	victim.y = 600;
	cells = {{"srvmissileb", 1016}, {"Param4", 32}, {"Param6", 768}};

	Check(Kill(Druid) == 0, "no debuff, no ring");
	states[268] = Debuff();
	Check(Kill(Druid) == 32 && rolls == 1, "a debuffed monster fires 32 missiles from one roll");
	Check(casts.size() == 32 && std::set<uint32_t>(casts.begin(), casts.end()).size() == 1, "the ring shares one cast id");
	const uint32_t firstCast = casts[0];
	Check(Kill(Druid) == 32 && casts[0] != firstCast, "the next ring has its own cast id");
	std::set<std::pair<int32_t, int32_t>> aims;
	int32_t sumX = 0, sumY = 0;
	for (const auto& m : made) {
		Check(m.request.owner == Druid && m.request.missileId == 1016 && m.request.skillId == 230 && m.request.level == 20, "owner, missile, skill, level");
		Check(m.request.x == 500 && m.request.y == 600 && m.request.targetUnit == D2RL::InvalidUnitHandle, "it starts at the dying monster");
		const auto& cold = m.overrides.damage[static_cast<uint32_t>(ring::combat::DamageType::Cold)];
		Check(cold.minimum == 6000 && cold.maximum == 6000, "the rolled cold x 768 / 128");
		Check(m.overrides.coldFrames == 150, "the cold length is not scaled");
		Check(m.overrides.mask == (ring::combat::MissileOverrideCold | ring::combat::MissileOverrideColdFrames), "only the cold is replaced");
		aims.insert({m.request.targetX, m.request.targetY});
		sumX += m.request.targetX - 500;
		sumY += m.request.targetY - 600;
	}
	Check(aims.size() == 32 && sumX == 0 && sumY == 0, "32 directions, a full circle");
	Check(rolledSkill == 230 && rolledLevel == 20, "the roll is the debuff's skill and level");
	Check(Kill(Other) == 32 && made[0].request.owner == Druid, "another killer: still the caster's ring");
	Check(Kill(D2RL::InvalidUnitHandle) == 32, "no killer: still a ring");
	states[282] = Debuff();
	Check(Kill(Druid) == 0, "poison_strike too: no ice ring (PD2)");
	states.erase(282);
	sourceGone = true;
	Check(Kill(Druid) == 0, "the caster left: no ring");
	sourceGone = false;
	states[268].sourceSkillLevel = 0;
	Check(Kill(Druid) == 0, "level 0: no ring");
	states[268].sourceSkillLevel = 20;
	victim.identity.type = D2RL::Lifecycle::UnitType::Player;
	Check(Kill(Druid) == 0, "a player fires none");
	victim.identity.type = D2RL::Lifecycle::UnitType::Monster;
	cells["srvmissileb"] = 0xffff;
	Check(Kill(Druid) == 0, "no srvmissileb, no ring");
	cells.erase("Param6");
	Check(warnings == 0, "no warning so far");
	for (int i = 0; i < 20; ++i) {
		Check(Kill(Druid) == 0, "an unreadable skill row: no ring");
	}
	Check(warnings == 1, "20 failed deaths write one warning");
}
