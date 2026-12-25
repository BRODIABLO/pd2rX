// Crushing blow, open wounds and Multiple Shot's filter on the SDK's item effect listener (BRODIABLO/Diablo#1591): one
// blow roll per hit, the per-hand chance, the event functions a Multiple Shot arrow may run, and what stays D2R's.
#include "../core-rules/item/crushing_blow.cpp"
#include "../core-rules/sdk_functions/item_effects.cpp"

#include <array>
#include <cstdlib>
#include <initializer_list>

namespace {

namespace combat = D2RL::Combat;
namespace rva = d2r::rva;
using itemrules::At;
using itemrules::Game;
using itemrules::Unit;

constexpr uint32_t Blow = 136, MapBlow = 461, Wound = 135;
constexpr uint16_t HandLayer = 0x78;  // the layer of a weapon's own crushing blow (seen in game)

int g_failures = 0;
combat::ItemEffectListener g_listener {};
combat::CrushingBlowListener g_blowListener {};
D2RL::CombatService g_combatService {.serviceSize = D2RL::CombatServiceSize, .serviceVersion = D2RL::CombatService::AbiVersion};
std::array<uint8_t, 0x200> g_attacker {}, g_target {};
std::array<uint8_t, 0x400> g_game {}, g_damage {};
std::array<std::array<uint8_t, 0x40>, 3> g_nodes {};
uint32_t g_seed[2] = {1, 0};
int g_draws = 0, g_blowCount = 0, g_ranged = 0;
int32_t g_total = 0, g_hand = 0, g_woundChance = 0;
bool g_dead = false, g_arrow = false;
uint32_t g_flagSeen = 0;

template <typename T>
void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
auto Attacker() -> Unit* { return reinterpret_cast<Unit*>(g_attacker.data()); }
auto Target() -> Unit* { return reinterpret_cast<Unit*>(g_target.data()); }

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

auto Dead(Unit*) noexcept -> int32_t { return g_dead ? 1 : 0; }
auto NoSkill(Unit*) noexcept -> void* { return nullptr; }
auto Seed(Unit*) noexcept -> uint32_t* {
	++g_draws;
	return g_seed;
}
auto Apply(Game*, Unit*, Unit*, d2r::CrushingBlowArgs* args) noexcept -> int32_t {
	g_ranged += args->missile;
	++g_blowCount;
	return 1;
}

// D2R's functions are called at the image base plus an address: put a jump to each fake there
template <typename Fn>
void Fake(uint8_t* image, uint64_t at, Fn* fake) {
	const uint8_t jump[6] = {0xff, 0x25, 0, 0, 0, 0};
	const auto target = reinterpret_cast<uint64_t>(fake);
	std::memcpy(image + at, jump, sizeof(jump));
	std::memcpy(image + at + sizeof(jump), &target, sizeof(target));
}

void Nodes(uint16_t event, std::initializer_list<std::pair<uint32_t, uint16_t>> list) {
	uint8_t* next = nullptr;
	size_t i = list.size();
	for (auto it = list.end(); it != list.begin();) {
		--it;
		uint8_t* node = g_nodes[--i].data();
		Put(node, rva::EventNodeEvent, event);
		Put(node, rva::EventNodeStat, static_cast<int32_t>(it->first));
		Put(node, d2r::EventNodeLayer, it->second);
		Put(node, rva::EventNodeNext, next);
		next = node;
	}
	Put(Attacker(), rva::UnitEventNodes, next);
}

auto Query(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = &g_combatService;
	return D2RL::ServiceQueryResult::Success;
}
void Quiet(const D2RL::PluginContext*, const char*) noexcept {}
const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Quiet, .logWarn = Quiet, .logError = Quiet, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

// True when the listener skips D2R's function
auto Raise(uint32_t handler, uint32_t event, uint64_t argument) -> bool {
	combat::ItemEffectEvent call {.structSize = combat::ItemEffectEventSize, .handler = handler, .eventType = event};
	call.game = reinterpret_cast<D2RL::Native::Game*>(g_game.data());
	call.ownerUnit = reinterpret_cast<D2RL::Native::Unit*>(Attacker());
	call.targetUnit = reinterpret_cast<D2RL::Native::Unit*>(Target());
	call.damage = reinterpret_cast<const D2RL::Native::DamageData*>(g_damage.data());
	call.argument = argument;
	g_listener.callback(&Context, &call, g_listener.userData);
	return call.action == combat::ItemEffectAction::Skip;
}
constexpr auto Item(uint32_t stat, uint16_t layer = 0) -> uint64_t { return uint64_t {stat} << 32 | layer; }

bool g_splashSkipped = false, g_blowSkipped = false;
// D2R's hit events for a missile: event 6 on the attacker unless the damage block says no procs
void HitEvents(Game*, Unit*, Unit*, int32_t, void* damage) noexcept {
	if ((At<uint32_t>(damage, 0) & 0x80) != 0 || At<uint8_t*>(Attacker(), rva::UnitEventNodes) == nullptr) {
		g_flagSeen = At<uint32_t>(damage, 0);
		return;
	}
	g_splashSkipped = Raise(20, 6, Item(198));
	g_flagSeen = At<uint32_t>(damage, 0);
	g_blowSkipped = Raise(16, 6, Item(Blow));
}

}  // namespace

// What crushing_blow.cpp takes from other files
namespace itemrules {
auto Stat(Unit*, uint32_t stat) noexcept -> int32_t { return stat == Blow ? g_total : stat == Wound ? g_woundChance : 0; }
}  // namespace itemrules
auto HandStatSum(Unit*, uint32_t stat) noexcept -> int32_t { return stat == Blow ? g_hand : 0; }
auto MultipleShotHit(const Unit*, const Unit*) noexcept -> bool { return g_arrow; }
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return true; }

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps the lines before it
	auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
	if (image == nullptr) {
		return EXIT_FAILURE;
	}
	d2r::imageBase = reinterpret_cast<uint64_t>(image);
	Fake(image, rva::UnitDead, Dead);
	Fake(image, rva::CurrentSkill, NoSkill);
	Fake(image, rva::UnitSeed, Seed);
	Fake(image, rva::CrushingBlowApply, Apply);
	Put(Target(), rva::UnitType, int32_t {1});
	g_combatService.registerItemEffectListener = [](const D2RL::PluginContext*, const combat::ItemEffectListener* listener, combat::ListenerHandle*) noexcept {
		g_listener = *listener;
		return combat::Result::Success;
	};
	g_combatService.registerCrushingBlowListener = [](const D2RL::PluginContext*, const combat::CrushingBlowListener*, combat::ListenerHandle*) noexcept {
		return combat::Result::Success;
	};
	Check(itemrules::InstallCrushingBlowListener(&Context), "the blow listener is on");
	Check(item_effects::Add(&Context, 16, itemrules::OnBlowHit) && item_effects::Add(&Context, 15, itemrules::OnWoundHit) &&
	          item_effects::SetFilter(&Context, itemrules::FilterMultipleShot), "the rules are on");

	g_hand = 100;
	Nodes(5, {{Blow, HandLayer}});
	Check(Raise(16, 5, Item(Blow, HandLayer)) && g_draws == 1 && g_blowCount == 1 && g_ranged == 0,
	      "a chance from one hand alone rolls, and D2R's blow is skipped");
	g_total = 100;
	Nodes(5, {{Blow, 0}, {198, 0}, {Blow, HandLayer}});
	Check(Raise(16, 5, Item(Blow)) && Raise(16, 5, Item(Blow, HandLayer)) && g_draws == 2 && g_blowCount == 2,
	      "two nodes of the stat give one roll and one blow");
	Nodes(6, {{Blow, 0}});
	Check(Raise(16, 6, Item(Blow)) && g_blowCount == 3 && g_ranged == 1, "a missile hit gives a ranged blow");
	Check(!Raise(16, 6, Item(MapBlow)) && !Raise(16, 5, 97) && g_blowCount == 3, "map monsters' and Smite's events stay D2R's");
	g_dead = true;
	Check(Raise(16, 6, Item(Blow)) && g_blowCount == 3, "a dead target takes no blow");
	g_dead = false;
	g_total = g_hand = 0;
	Check(Raise(16, 6, Item(Blow)) && g_blowCount == 3, "no chance, no blow, and D2R's does not run");

	g_woundChance = 1;  // rolls, and seldom lands
	g_draws = 0;
	Nodes(5, {{Wound, 0}});
	Check(Raise(15, 5, Item(Wound)) && g_draws == 1, "open wounds rolls once for its node");
	Check(Raise(15, 5, Wound) && g_draws == 1, "a Blood Golem's own event adds no second roll to the node's");
	Nodes(5, {});
	Check(Raise(15, 5, Wound) && g_draws == 2, "a Blood Golem's own event rolls when it is the only one");

	itemrules::g_missileHitEventsAddress = reinterpret_cast<uint64_t>(&HitEvents);
	const auto flags = [] { return At<uint32_t>(g_damage.data(), 0); };
	const auto shoot = [](bool arrow) {
		g_arrow = arrow;
		g_flagSeen = 0;
		g_splashSkipped = g_blowSkipped = false;
		Put(g_damage.data(), 0, uint32_t {0xa0});
		itemrules::MultipleShotHitEvents(reinterpret_cast<Game*>(g_game.data()), Attacker(), Target(), 1, g_damage.data());
	};
	g_total = 100;
	g_blowCount = 0;
	Nodes(6, {{198, 0}, {Blow, 0}});
	shoot(true);
	Check(g_splashSkipped && g_blowSkipped && g_blowCount == 1, "a Multiple Shot arrow gives a blow and no skill on hit");
	Check(g_flagSeen == 0xa0 && flags() == 0xa0, "the no-procs flag is back after the first event");
	shoot(false);
	Check(g_blowCount == 1 && flags() == 0xa0, "another missile without procs, such as Split Throw's, gives nothing");
	Nodes(6, {});
	shoot(true);
	Check(g_flagSeen == 0xa0 && g_blowCount == 1, "with no item events the flag never leaves the damage");
	Nodes(6, {{198, 0}});
	Check(!Raise(20, 6, Item(198)), "outside such a hit the skill on hit stays D2R's");

	std::printf("%s\n", g_failures == 0 ? "hit_effects_check: ok" : "hit_effects_check: FAILED");
	return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
