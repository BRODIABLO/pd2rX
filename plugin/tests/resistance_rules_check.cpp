// PD2's resistance limits (BRODIABLO/Diablo#2178): the maximum of 90, half of a resistance below 0 with its rounding, the
// floor of -100, the summon's 90, and the same on poison, cold and freeze length.
#include "../core-rules/skill/resistance_rules.cpp"
#include "kill_owner.h"
#include "sentry_pierce.h"

// The trap rule, whose listener runs first. Both files use the same local names; every header it needs is included above.
namespace trap_rule {
#include "../core-rules/skill/sentry_pierce.cpp"
}

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

constexpr D2RL::UnitHandle Player = 1, Golem = 2, GolemBolt = 3, Zombie = 4, ZombieBolt = 5, Mercenary = 6, Gone = 7, Trap = 8,
                           Wolf = 9, MercenaryBolt = 10, Fallen = 11;

int g_failures = 0;
std::string g_log;
D2RL::CombatService g_combatService {};
D2RL::UnitService g_unitService {};
D2RL::StatService g_statService {};
std::vector<D2RL::Stats::StatRule> g_rules;
combat::MitigationListener g_mitigation {};
std::vector<combat::MitigationListener> g_chain;  // the trap rule's listener and this one
uint64_t g_hitId = 0;
combat::TimedStateListener g_state {};
combat::ResistanceInfo g_answer {};
int32_t g_lengthResist = 0;
bool g_stateAccepted = true;
D2RL::UnitHandle g_hidden = D2RL::InvalidUnitHandle;  // withNativeUnit refuses it, getUnitInfo does not
bool g_allHidden = false;

void Check(const char* what, int32_t got, int32_t want) {
	std::printf("%s: %s (%d, want %d)\n", got == want ? "ok" : "FAIL", what, got, want);
	g_failures += got == want ? 0 : 1;
}

void __cdecl Log(const D2RL::PluginContext*, const char* line) noexcept { g_log += line; }

auto TypeOf(D2RL::UnitHandle unit) -> UnitType {
	return unit == Player ? UnitType::Player : unit == GolemBolt || unit == ZombieBolt || unit == MercenaryBolt ? UnitType::Missile : UnitType::Monster;
}

auto Owner(D2RL::UnitHandle unit) -> D2RL::UnitHandle {
	switch (unit) {
		case Golem:
		case Trap:
		case Wolf:
		case Mercenary: return Player;
		case GolemBolt: return Golem;
		case MercenaryBolt: return Mercenary;
		case Fallen: return Zombie;
		case ZombieBolt: return Zombie;
		default: return D2RL::InvalidUnitHandle;
	}
}

auto Identity(D2RL::UnitHandle unit) -> D2RL::Lifecycle::UnitIdentity {
	D2RL::Lifecycle::UnitIdentity identity {};
	identity.type = TypeOf(unit);
	identity.id = static_cast<uint32_t>(unit);
	return identity;
}

// The units as the game holds them: a monster's AI block names its owner, and a missile's owner comes from MissileOwner
struct NativeUnit {
	std::array<uint8_t, 0x200> unit {}, data {}, ai {};
};
std::array<NativeUnit, 16> g_native;
std::array<uint8_t, 16> g_game {};

template <class T>
void Put(std::array<uint8_t, 0x200>& at, int offset, T value) {
	std::memcpy(at.data() + offset, &value, sizeof(value));
}

auto Native(D2RL::UnitHandle unit) -> d2r::Unit* { return reinterpret_cast<d2r::Unit*>(g_native[unit].unit.data()); }

void MakeNative() {
	for (D2RL::UnitHandle unit = Player; unit <= Fallen; ++unit) {
		NativeUnit& made = g_native[unit];
		const bool owned = TypeOf(unit) == UnitType::Monster && Owner(unit) != D2RL::InvalidUnitHandle;
		Put(made.unit, d2r::rva::UnitType, static_cast<int32_t>(TypeOf(unit)));
		Put(made.unit, d2r::rva::UnitClassId, unit == Trap ? 412 : 0);  // lightningsentry
		Put(made.unit, d2r::rva::UnitIdField, static_cast<uint32_t>(unit));
		Put(made.unit, d2r::rva::UnitData, made.data.data());
		Put(made.data, 0x30, made.ai.data());
		Put(made.ai, 0x60, g_game.data());
		Put(made.ai, 0x68, owned ? static_cast<uint32_t>(Owner(unit)) : UINT32_MAX);
		Put(made.ai, 0x6c, owned ? static_cast<int32_t>(TypeOf(Owner(unit))) : 1);
	}
}

auto FindNative(d2r::Game*, int32_t type, uint32_t id) noexcept -> d2r::Unit* {
	return id >= Player && id <= Fallen && id != Gone && static_cast<int32_t>(TypeOf(id)) == type ? Native(id) : nullptr;
}

auto NativeMissileOwner(d2r::Game*, d2r::Unit* unit) noexcept -> d2r::Unit* {
	const auto id = d2r::At<uint32_t>(unit, d2r::rva::UnitIdField);
	return TypeOf(id) == UnitType::Missile ? Native(Owner(id)) : nullptr;
}

auto __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Combat ? static_cast<const void*>(&g_combatService)
	           : id == D2RL::ServiceId::Stat ? static_cast<const void*>(&g_statService)
	                                         : &g_unitService;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

// A maximum stat's total as the game stores it
auto Stored(uint32_t stat, uint32_t unit, int32_t total) -> int32_t {
	for (const auto& rule : g_rules) {
		if (rule.statId == stat && (rule.unitMask & unit) != 0) {
			D2RL::Stats::StatRuleEvent event {};
			event.statId = stat;
			event.nativeValue = event.value = total;
			rule.callback(&Context, &event, rule.userData);
			return event.value;
		}
	}
	return total;
}

// The resistance a hit ends with. `before` is the target's after pierce, D2RCore's own value its clamp.
auto Hit(D2RL::UnitHandle attacker, D2RL::UnitHandle target, int32_t before, combat::DamageType type = combat::DamageType::Fire) -> int32_t {
	combat::MitigationEvent event {.structSize = combat::MitigationEventSize, .type = type};
	event.hit.attacker = attacker;
	event.hit.target = target;
	event.baseDamage = 2560;
	event.beforeFloor = before;
	event.resistance = std::min(std::max(before, -100), 100);
	event.flags = before >= 100 ? combat::MitigationImmune : 0;
	g_mitigation.callback(&Context, &event, g_mitigation.userData);
	if (event.baseDamage != 2560 || event.beforeFloor != before || event.minimumResistance != -100) {
		Check("nothing but the resistance changes", 0, 1);
	}
	return event.resistance;
}

// The resistance a trap's hit ends with after both listeners, in the loader's order: the higher priority first
auto TrapHit(int32_t own, int32_t pierce, combat::DamageType type = combat::DamageType::Fire) -> int32_t {
	const int32_t before = own >= 100 ? own : own - pierce;
	g_answer = {.structSize = combat::ResistanceInfoSize, .resistance = std::max(before, -100), .baseResistance = own, .maximum = 100,
	            .pierce = own >= 100 ? 0 : pierce};
	combat::MitigationEvent event {.structSize = combat::MitigationEventSize, .type = type};
	event.hit.hitId = ++g_hitId;
	event.hit.attacker = Trap;
	event.hit.target = Zombie;
	event.baseDamage = 2560;
	event.beforeFloor = before;
	event.resistance = std::min(std::max(before, -100), 100);
	for (const auto& listener : g_chain) {
		listener.callback(&Context, &event, listener.userData);
	}
	return event.resistance;
}

// The frames a length of `full` ends with, worked out by the game with the same resistance first
auto Frames(combat::Origin origin, D2RL::UnitHandle source, D2RL::UnitHandle target, int32_t full, int32_t own, int32_t pierce) -> int32_t {
	const int32_t used = std::min(std::max(own - pierce, -100), 100);
	const bool poison = origin == combat::Origin::Poison;
	// poison damage has another resistance than poison length: 40 here, so a mix-up shows
	g_answer = {.structSize = combat::ResistanceInfoSize, .resistance = poison ? 40 - pierce : used, .baseResistance = poison ? 40 : own,
	            .maximum = 100, .pierce = pierce};
	g_lengthResist = poison ? own : 0;
	combat::TimedStateEvent event {.structSize = combat::TimedStateEventSize, .origin = origin};
	event.source = Identity(source);
	event.target = Identity(target);
	D2RL::UnitHandle root = source;
	while (Owner(root) != D2RL::InvalidUnitHandle) {
		root = Owner(root);
	}
	event.sourceRootOwner = Identity(root);
	event.value = 77;
	event.duration = full * (100 - used) / 100;
	g_state.callback(&Context, &event, g_state.userData);
	if (event.value != 77 || event.action != combat::StateAction::Native) {
		Check("nothing but the length changes", 0, 1);
	}
	return event.duration;
}

// The same for a mercenary hit by a monster. The game takes the difficulty penalty off and has a maximum: 75 for the poison
// length, which has no maximum stat, and 75 + the stat (held at 15) for cold and freeze.
auto MercenaryFrames(combat::Origin origin, int32_t full, int32_t own, int32_t penalty) -> int32_t {
	const bool poison = origin == combat::Origin::Poison;
	const int32_t used = std::min(std::max(own - penalty, -100), poison ? 75 : 90);
	g_answer = {.structSize = combat::ResistanceInfoSize, .resistance = poison ? 40 - penalty : used, .baseResistance = poison ? 40 : own,
	            .maximum = 90, .pierce = 0};
	g_lengthResist = poison ? own : 0;
	combat::TimedStateEvent event {.structSize = combat::TimedStateEventSize, .origin = origin};
	event.source = event.sourceRootOwner = Identity(Zombie);
	event.target = Identity(Mercenary);
	event.duration = full * (100 - used) / 100;
	g_state.callback(&Context, &event, g_state.userData);
	return event.duration;
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps the lines before it
	g_combatService.serviceSize = D2RL::CombatServiceSize;
	g_combatService.serviceVersion = D2RL::CombatService::AbiVersion;
	g_unitService.serviceSize = D2RL::UnitServiceSize;
	g_unitService.serviceVersion = D2RL::UnitService::AbiVersion;
	g_statService.serviceSize = sizeof(D2RL::StatService);
	g_statService.serviceVersion = D2RL::StatService::AbiVersion;
	g_statService.registerStatRule = [](const D2RL::PluginContext*, const D2RL::Stats::StatRule* rule, D2RL::Stats::RuleHandle* handle) noexcept {
		g_rules.push_back(*rule);
		*handle = g_rules.size();
		return D2RL::Stats::Result::Success;
	};
	g_statService.readStat = [](const D2RL::PluginContext*, D2RL::UnitHandle, uint32_t stat, uint32_t, D2RL::Stats::ValueKind, int32_t* value) noexcept {
		*value = stat == 110 ? g_lengthResist : 0;
		return D2RL::Stats::Result::Success;
	};
	g_combatService.registerMitigationListener = [](const D2RL::PluginContext*, const combat::MitigationListener* listener, combat::ListenerHandle* handle) noexcept {
		g_mitigation = *listener;
		*handle = 1;
		return combat::Result::Success;
	};
	g_combatService.registerTimedStateListener = [](const D2RL::PluginContext*, const combat::TimedStateListener* listener, combat::ListenerHandle* handle) noexcept {
		g_state = *listener;
		*handle = 2;
		return g_stateAccepted ? combat::Result::Success : combat::Result::Unavailable;
	};
	g_combatService.getEffectiveResistance = [](const D2RL::PluginContext*, D2RL::UnitHandle, D2RL::UnitHandle, combat::DamageType, combat::ResistanceInfo* out) noexcept {
		*out = g_answer;
		return combat::Result::Success;
	};
	g_unitService.getUnitInfo = [](const D2RL::PluginContext*, D2RL::UnitHandle unit, D2RL::Units::UnitInfo* info) noexcept {
		if (unit == Gone) {
			return D2RL::Units::Result::NotFound;
		}
		info->identity = Identity(unit);
		// PluginSDK 0.6.0 names no owner for a mercenary or a summon (D2RLoader/D2RLoader#272)
		info->owner = TypeOf(unit) == UnitType::Missile ? Owner(unit) : D2RL::InvalidUnitHandle;
		return D2RL::Units::Result::Success;
	};
	g_unitService.handleFromIdentity = [](const D2RL::PluginContext*, const D2RL::Lifecycle::UnitIdentity* identity, D2RL::UnitHandle* unit) noexcept {
		*unit = identity->id;
		return D2RL::Units::Result::Success;
	};
	MakeNative();
	d2r::sig::FindUnit.address = reinterpret_cast<uint64_t>(&FindNative);
	d2r::sig::MissileOwner.address = reinterpret_cast<uint64_t>(&NativeMissileOwner);
	d2r::sig::FindUnit.state = d2r::sig::MissileOwner.state = sigscan::State::Ok;
	g_unitService.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle unit, D2RL::Units::NativeUnitCallback callback, void* userData) noexcept {
		if (unit == Gone || unit == g_hidden || g_allHidden) {
			return D2RL::Units::Result::NotFound;
		}
		callback(context, reinterpret_cast<D2RL::Native::Game*>(g_game.data()), reinterpret_cast<D2RL::Native::Unit*>(Native(unit)), userData);
		return D2RL::Units::Result::Success;
	};
	g_unitService.handleFromNative = [](const D2RL::PluginContext*, const D2RL::Native::Unit* unit, D2RL::UnitHandle* handle) noexcept {
		*handle = d2r::At<uint32_t>(reinterpret_cast<const d2r::Unit*>(unit), d2r::rva::UnitIdField);
		return D2RL::Units::Result::Success;
	};
	plog::Init(&Context, "core-rules");

	char report[256] = "";
	g_stateAccepted = false;
	Check("a refused listener is reported", InstallResistanceRules(&Context, report, sizeof(report)) ? 1 : 0, 0);
	Check("with its reason", std::string(report).find("FAILED (timed state listener refused)") != std::string::npos ? 1 : 0, 1);
	g_stateAccepted = true;
	d2r::sig::FindUnit.state = sigscan::State::NotFound;
	report[0] = '\0';
	Check("a missing owner lookup is reported", InstallResistanceRules(&Context, report, sizeof(report)) ? 1 : 0, 0);
	d2r::sig::FindUnit.state = sigscan::State::Ok;
	g_rules.clear();
	report[0] = '\0';
	Check("installs", InstallResistanceRules(&Context, report, sizeof(report)) ? 1 : 0, 1);
	Check("runs after sentry_pierce.cpp", g_mitigation.priority < INT32_MAX ? 1 : 0, 1);
	Check("hears cold and freeze", static_cast<int32_t>(g_state.flags & combat::ListenerIncludeCold) != 0 ? 1 : 0, 1);

	for (const uint32_t stat : {38U, 40U, 42U, 44U, 46U}) {
		for (const uint32_t unit : {D2RL::Stats::RulePlayers, D2RL::Stats::RuleMonsters}) {
			Check("maximum: +30 gives 90", 75 + Stored(stat, unit, 30), 90);
			Check("maximum: +16 gives 90", 75 + Stored(stat, unit, 16), 90);
			Check("maximum: +14 stays 89", 75 + Stored(stat, unit, 14), 89);
			Check("maximum: a map's -10 stays 65", 75 + Stored(stat, unit, -10), 65);
		}
	}
	Check("maximum: physical resistance has no rule here", Stored(36, D2RL::Stats::RulePlayers, 60), 60);

	Check("half: -60 is -30", Hit(Player, Zombie, -60), -30);
	Check("half: -47 is -23, toward 0", Hit(Player, Zombie, -47), -23);
	Check("half: -1 is 0", Hit(Player, Zombie, -1), 0);
	Check("half comes before the floor: -150 is -75", Hit(Player, Zombie, -150), -75);
	Check("floor: -200 is -100", Hit(Player, Zombie, -200), -100);
	Check("floor: -260 is -100", Hit(Player, Zombie, -260), -100);
	Check("half: a summon's missile", Hit(GolemBolt, Zombie, -60), -30);
	Check("half: a mercenary", Hit(Mercenary, Zombie, -60), -30);
	Check("half: a mercenary's missile", Hit(MercenaryBolt, Zombie, -60), -30);
	Check("half: a Druid's wolf", Hit(Wolf, Zombie, -60), -30);
	Check("no half: a monster's minion", Hit(Fallen, Golem, -60), -60);
	Check("half: physical too", Hit(Player, Zombie, -60, combat::DamageType::Physical), -30);
	Check("no half: a monster's missile", Hit(ZombieBolt, Golem, -60), -60);
	Check("no half: a monster's hit keeps the floor", Hit(Zombie, Golem, -150), -100);
	Check("no half: a player as the target", Hit(Player, Player, -60), -60);
	Check("no half: an attacker that is gone", Hit(Gone, Zombie, -60), -60);
	// D2RLoader/D2RLoader#281: withNativeUnit refuses a unit that kept the game's hidden flag, as a mercenary can
	g_log.clear();
	g_hidden = Mercenary;
	Check("half: a mercenary that withNativeUnit refuses", Hit(Mercenary, Zombie, -60), -30);
	Check("half: its missile", Hit(MercenaryBolt, Zombie, -60), -30);
	Check("the refusal is logged with its result", g_log.find("monster 6") != std::string::npos && g_log.find("result 5") != std::string::npos ? 1 : 0, 1);
	g_log.clear();
	Hit(Mercenary, Zombie, -60);
	Check("but once", static_cast<int32_t>(g_log.size()), 0);
	g_hidden = Fallen;
	Check("no half: a monster's minion that withNativeUnit refuses", Hit(Fallen, Golem, -60), -60);
	g_hidden = Wolf;
	Check("summon: one that withNativeUnit refuses, 95 is 90", Hit(Zombie, Wolf, 95), 90);
	Check("length: a summon that withNativeUnit refuses, 95 gets a tenth", Frames(combat::Origin::Chill, Zombie, Wolf, 200, 95, 0), 20);
	g_allHidden = true;
	g_unreadLogged = false;
	Check("no half: no unit of the hit can be read", Hit(Mercenary, Zombie, -60), -60);
	Check("and that is logged", g_log.find("owner not read") != std::string::npos ? 1 : 0, 1);
	g_allHidden = false;
	g_hidden = D2RL::InvalidUnitHandle;
	Check("0 stays", Hit(Player, Zombie, 0), 0);

	Check("summon: 190 is 90", Hit(Zombie, Golem, 190), 90);
	Check("summon: a Druid's wolf at 95 is 90", Hit(Zombie, Wolf, 95), 90);
	Check("a monster's minion at 95 stays", Hit(Player, Fallen, 95), 95);
	Check("summon: 95 is 90", Hit(Zombie, Golem, 95), 90);
	Check("summon: 90 stays", Hit(Zombie, Golem, 90), 90);
	Check("summon: 40 stays", Hit(Zombie, Golem, 40), 40);
	Check("a monster above 99 stays immune", Hit(Player, Zombie, 120), 100);
	Check("a monster at 95 stays", Hit(Player, Zombie, 95), 95);

	for (const auto origin : {combat::Origin::Poison, combat::Origin::Chill, combat::Origin::Freeze}) {
		Check("length: -50 gives +25%", Frames(origin, Player, Zombie, 200, 0, 50), 250);
		Check("length: -150 gives +75%", Frames(origin, Player, Zombie, 200, 0, 150), 350);
		Check("length: -47 of 101 frames gives 124", Frames(origin, Player, Zombie, 101, 0, 47), 124);
		Check("length: a summon's missile", Frames(origin, GolemBolt, Zombie, 200, 0, 50), 250);
		Check("length: a monster's own stays +50%", Frames(origin, Zombie, Golem, 200, 0, 50), 300);
		Check("length: 30 stays", Frames(origin, Player, Zombie, 200, 30, 0), 140);
		Check("length: a summon at 95 gets a tenth", Frames(origin, Zombie, Golem, 200, 95, 0), 20);
		Check("length: a Druid's wolf at 95 gets a tenth", Frames(origin, Zombie, Wolf, 200, 95, 0), 20);
		Check("length: a monster at 95 stays", Frames(origin, Player, Zombie, 200, 95, 0), 10);
		Check("length: a player's own is left alone", Frames(origin, Zombie, Player, 200, 0, 50), 300);
	}
	Check("length: a mercenary's poison at 95 keeps the game's 75", MercenaryFrames(combat::Origin::Poison, 420, 95, 0), 105);
	Check("length: a mercenary's poison at 99 keeps the game's 75", MercenaryFrames(combat::Origin::Poison, 420, 99, 0), 105);
	Check("length: a mercenary's poison at 95 with a penalty of 100 keeps its -5", MercenaryFrames(combat::Origin::Poison, 420, 95, 100), 441);
	Check("length: a mercenary's poison below 0 is not halved", MercenaryFrames(combat::Origin::Poison, 200, 40, 100), 320);
	for (const auto origin : {combat::Origin::Chill, combat::Origin::Freeze}) {
		Check("length: a mercenary's cold at 99 keeps 90", MercenaryFrames(origin, 200, 99, 0), 20);
		Check("length: a mercenary's cold below 0 is not halved", MercenaryFrames(origin, 200, 40, 100), 320);
	}
	Check("length: a burn is left alone", Frames(combat::Origin::Burn, Player, Zombie, 200, 0, 50), 300);

	// A trap's hit: sentry_pierce.cpp takes the caster's pierce out first, then the half counts the trap's own value
	const combat::MitigationListener limits = g_mitigation;
	Check("the trap rule installs", trap_rule::InstallSentryPierce(&Context, report, sizeof(report)) ? 1 : 0, 1);
	g_chain = {limits, g_mitigation};
	std::stable_sort(g_chain.begin(), g_chain.end(), [](const auto& a, const auto& b) { return a.priority > b.priority; });
	Check("trap: -150 with pierce 50 is -75", TrapHit(-150, 50), -75);
	Check("trap: -120 with pierce 200 is -60", TrapHit(-120, 200), -60);
	Check("trap: -260 with pierce 50 is -100", TrapHit(-260, 50), -100);
	Check("trap: -60 with pierce 50 is -30", TrapHit(-60, 50), -30);
	Check("trap: -60 with pierce 150 is -30", TrapHit(-60, 150), -30);
	Check("trap: 40 with pierce 150 stays 40", TrapHit(40, 150), 40);
	Check("trap: -150 without pierce is -75", TrapHit(-150, 0), -75);
	TrapHit(-150, 50);
	Check("trap: no value is left for a physical hit", TrapHit(-180, 0, combat::DamageType::Physical), -90);
	TrapHit(-150, 50);
	Check("trap: no value is left for the next hit without pierce", TrapHit(-180, 0), -90);

	std::printf("%d failures\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
