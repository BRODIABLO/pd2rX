// Runs srvdo 55's added damage (#3611) with the engine calls replaced by host probes and the loader's hits by events.
#include "../core-rules/skill/corpse_blast.cpp"
#include "sdk_functions_double.h"

#include <array>
#include <cstdlib>

namespace {
std::array<uint8_t, 0x400> gameBytes {}, unitBytes {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* unit = reinterpret_cast<Unit*>(unitBytes.data());
int elementals = 0;
int32_t physMin = 512, physMax = 1024;
bool corpse = true, handleKnown = true, nested = false;
uint32_t spreadRange = 0;
constexpr D2RL::UnitHandle Caster = 7, Other = 8;
constexpr uint32_t Blast = 74;
combat::DamageBuildListener listener {};
combat::DamageBuildEvent hits[7], inner, after;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Elemental(Unit* caster, void* damage, int32_t skill, int32_t level) noexcept {
	Check(caster == unit && skill == 74 && level == 12, "the cast's skill and level roll the fire part");
	++elementals;
	*reinterpret_cast<int32_t*>(static_cast<uint8_t*>(damage) + d2r::rva::DmgFire) += 300;
}
auto Min(uint32_t, Unit*, int32_t skill, int32_t level, int32_t weapon) noexcept -> int32_t {
	Check(skill == 74 && level == 12 && weapon == 0, "the physical part is the skill's own");
	return physMin;
}
auto Max(uint32_t, Unit*, int32_t, int32_t, int32_t) noexcept -> int32_t { return physMax; }

// One hit as the loader reports it: the corpse's physical and fire
auto Hit(D2RL::UnitHandle attacker, uint32_t skill, uint32_t flags, int32_t physical, int32_t fire = 2000) -> combat::DamageBuildEvent {
	combat::DamageBuildEvent event {.structSize = combat::DamageBuildEventSize};
	event.hit = {.attacker = attacker, .skillId = skill, .flags = flags};
	event.nativeDamage[0] = event.damage[0] = physical;
	event.nativeDamage[1] = event.damage[1] = fire;
	listener.callback(nullptr, &event, listener.userData);
	return event;
}
// 0x55da50: a near and a far unit, then what a kill may set off inside the hits (no hit when the corpse is refused)
auto Stock(Game*, Unit*, int32_t, int32_t) noexcept -> int64_t {
	if (!corpse) {
		return 0;
	}
	hits[0] = Hit(Caster, 0, 0, 1000);  // as D2RLoader 1.4.2 reports the area hit: no skill
	hits[1] = Hit(Caster, 350, 0, 1000);
	hits[2] = Hit(Other, Blast, 0, 1000);
	hits[3] = Hit(Caster, Blast, combat::HitMissile, 1000);
	hits[4] = Hit(Caster, 0, 0, 0);
	hits[5] = Hit(Caster, 0, 0, 1000, 0);
	hits[6] = Hit(Caster, Blast, 0, 1000);
	if (std::exchange(nested, false)) {  // a kill sets off another blast: a corpse with other fire damage, its own roll
		g_stock = [](Game*, Unit*, int32_t, int32_t) noexcept -> int64_t {
			inner = Hit(Caster, 0, 0, 1000, 5000);
			return 1;
		};
		SrvDoCorpseBlast(game, unit, 74, 12);
		g_stock = Stock;
		after = Hit(Caster, 0, 0, 1000);
	}
	return 1;
}
auto Same(const combat::DamageBuildEvent& event) -> bool { return std::memcmp(event.damage, event.nativeDamage, sizeof(event.damage)) == 0; }
auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	static D2RL::CombatService fight {};
	static D2RL::UnitService units {};
	fight.serviceSize = D2RL::CombatServiceSize;
	fight.serviceVersion = D2RL::CombatService::AbiVersion;
	fight.registerDamageBuildListener = [](const D2RL::PluginContext*, const combat::DamageBuildListener* l, combat::ListenerHandle* handle) noexcept {
		listener = *l;
		*handle = 1;
		return combat::Result::Success;
	};
	units.serviceSize = D2RL::UnitServiceSize;
	units.serviceVersion = D2RL::UnitService::AbiVersion;
	units.handleFromNative = [](const D2RL::PluginContext*, const D2RL::Native::Unit* native, D2RL::UnitHandle* handle) noexcept {
		*handle = Caster;
		return handleKnown && native == reinterpret_cast<const D2RL::Native::Unit*>(unit) ? D2RL::Units::Result::Success : D2RL::Units::Result::NotFound;
	};
	units.rollUnitRandom = [](const D2RL::PluginContext*, D2RL::UnitHandle roller, uint32_t range, uint32_t* value) noexcept {
		Check(roller == Caster && range > 0, "the caster's seed rolls the physical part");
		spreadRange = range;
		*value = range - 1;
		return D2RL::Units::Result::Success;
	};
	*service = id == D2RL::ServiceId::Combat ? static_cast<const void*>(&fight) : &units;
	return D2RL::ServiceQueryResult::Success;
}
}  // namespace

int main() {
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	Bind(d2r::sig::ElementalDamage, Elemental);
	Bind(d2r::sig::SkillPhysMin, Min);
	Bind(d2r::sig::SkillPhysMax, Max);
	const char* why = Install(&context);
	Check(why != nullptr && std::strcmp(why, "srvdo 55 refused") == 0 && listener.structSize == combat::DamageBuildListenerSize,
	      "the listener goes in first; a refused slot is reported");
	g_stock = Stock;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 1 && elementals == 1 && hits[0].damage[1] == 2300, "the fire roll adds to the corpse's fire");
	Check(spreadRange == 512 && hits[0].damage[0] == 2023, "min + rand(max - min) adds to the corpse's physical");
	Check(hits[4].damage[0] == 0 && hits[4].damage[1] == 2300, "a unit past half the radius gets the fire of the same roll and no physical");
	Check(Same(hits[1]) && Same(hits[2]) && Same(hits[3]) && Same(hits[5]),
	      "another skill, another unit, a missile or a plain hit inside the hits gets none of it");
	Check(hits[6].damage[1] == 2300, "a loader that names the blast's skill works too");
	nested = true;
	elementals = 0;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 1 && elementals == 2 && inner.damage[1] == 5300, "a blast inside a blast rolls its own damage");
	Check(after.damage[1] == 2300 && after.damage[0] == 2023, "the outer blast goes on with its own roll");
	elementals = 1;
	physMax = physMin;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 1 && elementals == 2 && hits[0].damage[0] == 1512, "an empty range adds min; each cast rolls once");
	corpse = false;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 0 && elementals == 2, "a refused corpse rolls nothing");
	Check(Same(Hit(Caster, 0, 0, 1000)), "a later hit outside the cast (srvdo 153) stays D2R's");
	corpse = true;
	handleKnown = false;
	Check(SrvDoCorpseBlast(game, unit, 74, 12) == 1 && Same(hits[0]), "a caster the SDK does not know casts D2R's blast");
}
