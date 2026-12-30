// Rolls crushing blow on a hit and on its splash: Smite's splash hits roll it as every other skill's do (#3920).
// pd2rX: a hit rolls in the item effect listener's rule, and DealSplash calls SmiteSplashBlow after a splash hit's events.
#include "../core-rules/item/crushing_blow.cpp"

#include <array>
#include <cstdlib>

namespace {
using namespace d2r::rva;
constexpr int32_t Attack = 0, Life = 1000 << 8;
std::array<uint8_t, 0x400> gameBytes {}, paladinBytes {}, monsterBytes {}, block {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* paladin = reinterpret_cast<Unit*>(paladinBytes.data());
Unit* monster = reinterpret_cast<Unit*>(monsterBytes.data());
uint32_t seed[2] = {1, 0};
int32_t current = Attack, itemChance = 0, smiteChance = 0, life = Life;
bool dead = false;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Skill(Unit*) noexcept -> void* { return &current; }
auto SkillId(const void* skill, const char*, int32_t) noexcept -> int32_t { return *static_cast<const int32_t*>(skill); }
auto SkillLevel(Unit*, void*, int32_t) noexcept -> int32_t { return 20; }
auto Dead(Unit*) noexcept -> int32_t { return dead ? 1 : 0; }
auto Id(Unit*, const char*, int32_t) noexcept -> int32_t { return 1; }
auto Find(Game*, int32_t, uint32_t) noexcept -> Unit* { return paladin; }
auto Seed(Unit*) noexcept -> uint32_t* { return seed; }
auto MonStats(uint32_t, int32_t) noexcept -> const uint8_t* { return nullptr; }
auto SkillRecord(uint32_t, int32_t) noexcept -> uint8_t* { return nullptr; }
// D2R's function: the loader takes what BlowListener set from the target's life
auto Apply(Game*, Unit* attacker, Unit* target, d2r::CrushingBlowArgs* args) noexcept -> int32_t {
	D2RL::Combat::CrushingBlowEvent event {.structSize = D2RL::Combat::CrushingBlowEventSize};
	event.game = reinterpret_cast<decltype(event.game)>(game);
	event.attackerUnit = reinterpret_cast<decltype(event.attackerUnit)>(attacker);
	event.targetUnit = reinterpret_cast<decltype(event.targetUnit)>(target);
	event.life = life;
	event.ranged = args->missile;
	itemrules::BlowListener(nullptr, &event, nullptr);
	life -= event.damage;
	return 1;
}

// The life one hit's crushing blow takes: 1/8 on a monster, or nothing
auto Blow(int32_t skill, bool splash) noexcept -> int32_t {
	current = skill;
	life = Life;
	if (itemChance > 0) {  // the stat's event node raises the listener's rule; without the item there is none
		item_effects::Call call {};
		call.game = game;
		call.unit = paladin;
		call.target = monster;
		call.damage = block.data();
		call.event = itemrules::EventMeleeDamage;
		call.handler = 16;
		call.argument = uint64_t {itemrules::StatCrushingBlow} << 32;
		itemrules::OnBlowHit(call);
	}
	if (splash) {
		itemrules::SmiteSplashBlow(game, paladin, monster, block.data());
	}
	return Life - life;
}
}  // namespace

// The parts of core-rules these hits do not reach
namespace pd2r::skills {
auto SmiteBlowChance(Game*, Unit* unit, int32_t level) noexcept -> int32_t {
	Check(unit == paladin && level == 20, "Smite's chance is the Paladin's, at Smite's level");
	return smiteChance;
}
}  // namespace pd2r::skills
namespace itemrules {
auto Stat(Unit* unit, uint32_t stat) noexcept -> int32_t {
	return unit == paladin ? (stat == StatCrushingBlow ? itemChance : 0) : (stat == StatLife || stat == StatMaxLife ? life : 0);
}
}
auto HandStatSum(Unit*, uint32_t) noexcept -> int32_t { return 0; }
auto OuterMissileHit(const Unit*, const Unit*) noexcept -> bool { return false; }
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }

namespace item_effects {  // the item's stat is one node, layer 0
auto Add(const D2RL::PluginContext*, uint32_t, Rule) noexcept -> bool { return true; }
auto SetFilter(const D2RL::PluginContext*, Rule) noexcept -> bool { return true; }
auto FirstLayer(Unit*, int32_t, int32_t) noexcept -> int32_t { return 0; }
}  // namespace item_effects

int main() {
	Bind(d2r::sig::CurrentSkill, Skill);
	Bind(d2r::sig::UnitSkillId, SkillId);
	Bind(d2r::sig::UnitSkillLevel, SkillLevel);
	Bind(d2r::sig::UnitDead, Dead);
	Bind(d2r::sig::UnitId, Id);
	Bind(d2r::sig::FindUnit, Find);
	Bind(d2r::sig::UnitSeed, Seed);
	Bind(d2r::sig::MonStatsRecord, MonStats);
	Bind(d2r::sig::CrushingBlowApply, Apply);
	d2r::api.getSkillRecord = SkillRecord;
	itemrules::g_blowListener = true;
	*reinterpret_cast<int32_t*>(monsterBytes.data() + UnitType) = 1;

	itemChance = 100;
	Check(Blow(Attack, false) == Life / 8 && Blow(Attack, true) == Life / 8, "another skill's hit and its splash roll the item's chance");
	smiteChance = 100;
	Check(Blow(SkillSmite, false) == 0, "Smite's own hit is not rolled a second time here");
	Check(Blow(SkillSmite, true) == Life / 8, "Smite's splash hits roll it");
	itemChance = 0;
	Check(Blow(SkillSmite, true) == Life / 8, "with Smite's own chance and no crushing blow item too");
	Check(Blow(Attack, true) == 0, "another skill needs the item");
	smiteChance = 0;
	itemChance = 100;
	Check(Blow(SkillSmite, true) == 0, "the splash rolls Smite's chance, which holds the item's");
	smiteChance = 100;
	dead = true;
	Check(Blow(SkillSmite, true) == 0, "a monster the splash killed takes none");
}
