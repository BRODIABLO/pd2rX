// core-ui: map notes (BRODIABLO/Diablo#1799): the danger limits that depend on the character hovering the map. The limits
// are the numbers of Erazure-Main.filter's map warnings (NOTICE.md); the code is ours. No engine or Windows types (host
// check plugin/tests/map_notes_check.cpp). The caller passes the values of the character screen, so how they are read
// from the game stays out of the rules. Lower block and monster defense are not judged.
#pragma once

#include "map_danger.h"

#include <algorithm>
#include <cstdint>

namespace pd2rx::item_notes::maps {

// difficultylevels.txt `ResistPenalty` of Hell, where every map is played. The game's stats do not carry it (measured)
inline constexpr int HellResistPenalty = -100;

struct Character {
	int classId = -1, level = 1;                        // 0 ama, 1 sor, 2 nec, 3 pal, 4 bar, 5 dru, 6 ass, 7 wlk
	int64_t maxLife256 = 0;                             // maximum life in 1/256
	int replenish = 0;                                  // replenish life, 1/256 a frame
	int hitRecovery = 0;                                // faster hit recovery, %
	int fireRes = 0, coldRes = 0, lightRes = 0;         // with the difficulty penalty, before the cap
	int maxFireRes = 0, maxColdRes = 0, maxLightRes = 0;  // added to the cap of 75
	int baseDefense = 0;                                // stat 31 (the items' defense) + dexterity / 4
	int defensePercent = 0;                             // skill_armor_percent + item_armor_percent + Holy Shield's bonus
	int defenseOverride = 0;                            // armor_override_percent, on the finished value (Berserk)
	auto operator==(const Character&) const -> bool = default;
};

// The values the map limits depend on, by itemstatcost.txt row; maximum life and replenish life are in 1/256 as the game
// stores them. `readTotal` gives a maximum resistance before core-rules holds the stat at 15 (common/resistance_rules.h):
// what a character has over 15 still makes up for a map that lowers the maximum.
template <typename Read, typename ReadTotal>
constexpr auto CharacterStats(Read&& read, ReadTotal&& readTotal) noexcept -> Character {
	constexpr int Dexterity = 2, MaxLife = 7, ItemDefensePercent = 16, Defense = 31, FireRes = 39, MaxFireRes = 40, LightRes = 41,
	              MaxLightRes = 42, ColdRes = 43, MaxColdRes = 44, Replenish = 74, HitRecovery = 99, SkillDefensePercent = 171,
	              DefenseOverride = 182;
	Character out;
	out.maxLife256 = read(MaxLife);
	out.replenish = read(Replenish);
	out.hitRecovery = read(HitRecovery);
	out.fireRes = read(FireRes);
	out.coldRes = read(ColdRes);
	out.lightRes = read(LightRes);
	out.maxFireRes = readTotal(MaxFireRes);
	out.maxColdRes = readTotal(MaxColdRes);
	out.maxLightRes = readTotal(MaxLightRes);
	out.baseDefense = read(Defense) + read(Dexterity) / 4;
	out.defensePercent = read(SkillDefensePercent) + read(ItemDefensePercent);
	out.defenseOverride = read(DefenseOverride);
	return out;
}

// The character without what the map they are in gives them (`map`: the same values in that map's stat list), so a hovered
// map is judged alone. The cap and the floor of the resistances come after this. The map's maximum life percent stays in:
// no map rolls it.
constexpr auto WithoutMap(Character c, const Character& map) -> Character {
	c.replenish -= map.replenish;
	c.hitRecovery -= map.hitRecovery;
	c.fireRes -= map.fireRes;
	c.coldRes -= map.coldRes;
	c.lightRes -= map.lightRes;
	c.maxFireRes -= map.maxFireRes;
	c.maxColdRes -= map.maxColdRes;
	c.maxLightRes -= map.maxLightRes;
	c.baseDefense -= map.baseDefense;
	c.defensePercent -= map.defensePercent;
	c.defenseOverride -= map.defenseOverride;
	return c;
}

// The character's defense on a map that rolls `roll`, 0 without a map, as the game works it out for the character screen
// and for a monster's to-hit roll (0x347b10, D2RLoader 1.4.2). A map's defense roll becomes the player's
// item_armor_percent (core-events/maps/native_stats.h), so it adds to the character's own percents
constexpr auto Defense(const Character& c, int roll) -> int {
	const int64_t base = c.baseDefense, bonus = base * (c.defensePercent + roll) / 100;
	const int64_t defense = base > 0 ? base + bonus : base - bonus;
	return static_cast<int>(defense + defense * c.defenseOverride / 100);
}

inline auto MonsterLevel(const Map& map, const Rolls& r) -> int { return map.areaLevel + r[MapStat::AreaLevel]; }

// A normal monster's attack rating in Hell: monlvl.txt's ladder value plus a fifth (monstats A1TH of the usual row)
inline auto MonsterToHit(const MapTables& tables, int level) -> int {
	const auto it = tables.monsterToHit.find(level);
	return it != tables.monsterToHit.end() ? it->second * 120 / 100 : 0;
}

// Seconds until a life drain of `roll` takes all life; -1 when life does not fall
inline auto DrainSeconds(const Character& c, int roll) -> int64_t {
	const int change = c.replenish + roll;
	return roll < 0 && change < 0 ? c.maxLife256 / (25 * static_cast<int64_t>(-change)) : -1;
}

// Resistance points lost to `roll`, after the cap the map's `maxRoll` lowers; resistance over that cap soaks the roll,
// and the game stops at -100
inline auto ResistLost(int resist, int maxBonus, int roll, int maxRoll) -> int {
	const int cap = std::min(90, 75 + maxBonus + maxRoll);  // 90: common/resistance_rules.h
	return std::max(-100, std::min(cap, resist)) - std::max(-100, std::min(cap, resist + roll));
}

// The chance to hit in %, 5 to 100, as core-rules rolls it: PD2's formula (Pd2Chance in core-rules/skill/common.h,
// repeated here because that header needs the engine; tools/tests/test_to_hit.py pins both)
constexpr auto HitChance(int attackRating, int defense, int monsterLevel, int level) -> int {
	if (defense < 0) {
		attackRating -= defense;
		defense = 0;
	}
	if (attackRating < 0) {
		defense -= attackRating;
		attackRating = 0;
	}
	const int sum = attackRating + defense;
	const int ratio = sum != 0 ? 111 * attackRating / sum : 100;
	const int levels = level + monsterLevel;
	if (levels == 0) {
		return 5;
	}
	const int chance = ratio * monsterLevel * 2 / levels;
	if (chance < 5) {
		return 5;
	}
	if (chance <= 95 || monsterLevel == 0) {
		return std::min(chance, 100);
	}
	// over 95, the ratio's part above the one that gives 95 counts for 90/111
	int over = ratio - 95 * levels / (2 * monsterLevel);
	if (sum != 0) {
		over = sum * over / 111 * 90 / sum;
	}
	return std::min(over * monsterLevel * 2 / levels + 95, 100);
}
static_assert(HitChance(1000, 1000, 50, 50) == 55);
static_assert(HitChance(3000, 1000, 50, 50) == 83);
static_assert(HitChance(5000, 500, 50, 50) == 99);
static_assert(HitChance(10000, 100, 85, 85) == 100);
static_assert(HitChance(5000, 500, 90, 99) == 95);
static_assert(HitChance(10, 1000, 10, 80) == 5);
static_assert(HitChance(0, 0, 50, 50) == 100);
static_assert(HitChance(100, 100, 0, 0) == 5);

// How many more monster hits land, in %
inline auto MoreHits(double before, double after) -> int { return static_cast<int>(100.0 * after / before - 100.0 + 1e-9); }

// The slowest total the game's recovery formula handles. At -36 or lower its animation rate goes negative
// (BRODIABLO/Diablo#1965), and the formula below divides by zero at -120
inline constexpr int SlowestHitRecovery = -35;

// Frames of one hit recovery from the class's default table; 0 when the class has no known table or the total is under
// SlowestHitRecovery
inline auto RecoveryFrames(int classId, int hitRecovery) -> int {
	constexpr int Base[] = {1536, 2048, 1792, 1280, 1280, 1792, 1280, 1792};  // animdata.d2 GH frames x 256
	if (classId < 0 || classId >= static_cast<int>(std::size(Base)) || hitRecovery < SlowestHitRecovery) {
		return 0;
	}
	const int size = hitRecovery < 0 ? -hitRecovery : hitRecovery;
	const int effective = (120 * size / (120 + hitRecovery)) * (hitRecovery < 0 ? -1 : 1);
	const int speed = (50 + effective) * 256 / 100;
	return speed > 0 ? (Base[classId] + speed - 1) / speed : 0;
}

// The colours of the rolls judged against `c`. `monsterLevel` and `monsterAttackRating` are those of a normal monster of
// the map. None on treacherous maps.
inline auto CharacterColours(Kind kind, const Rolls& r, const Character& c, int monsterLevel, int monsterAttackRating)
    -> Colours {
	Colours out {};
	if (kind == Kind::NotAMap || r[MapStat::Treacherous] > 0) {
		return out;
	}
	const auto set = [&](MapStat s, Colour colour) { out[static_cast<size_t>(s)] = colour; };
	const auto grade = [&](MapStat s, int value, int red, int purple) {
		if (value >= purple) {
			set(s, Colour::Purple);
		} else if (value >= red) {
			set(s, Colour::Red);
		}
	};
	if (const int64_t seconds = DrainSeconds(c, r[MapStat::LifeDrain]); seconds >= 0 && seconds < 150) {
		set(MapStat::LifeDrain, seconds < 90 ? Colour::Purple : Colour::Red);
	}
	struct Element {
		MapStat roll, max;
		int resist, bonus;
	};
	const Element elements[] = {{MapStat::FireRes, MapStat::MaxFireRes, c.fireRes, c.maxFireRes},
	                            {MapStat::ColdRes, MapStat::MaxColdRes, c.coldRes, c.maxColdRes},
	                            {MapStat::LightRes, MapStat::MaxLightRes, c.lightRes, c.maxLightRes}};
	int lost = 0;
	for (const Element& e : elements) {
		if (r[e.roll] < 0) {
			lost = std::max(lost, ResistLost(e.resist, e.bonus, r[e.roll], r[e.max]));
		}
	}
	// 5 to 9 points count only on uncorrupted tier maps
	const int redFrom = IsTierMap(kind) && r[MapStat::Corrupted] <= 0 ? 5 : 10;
	for (const MapStat s : {MapStat::FireRes, MapStat::ColdRes, MapStat::LightRes, MapStat::PoisonRes}) {
		if (r[s] < 0) {
			grade(s, lost, redFrom, 15);
		}
	}
	if (monsterLevel > 0 && monsterAttackRating > 0) {
		const int now = HitChance(monsterAttackRating, Defense(c, 0), monsterLevel, c.level);
		if (const int roll = r[MapStat::PlayerDefense]; roll < 0) {
			const int on = HitChance(monsterAttackRating, Defense(c, roll), monsterLevel, c.level);
			grade(MapStat::PlayerDefense, MoreHits(now, on), 15, 50);
		}
		// dungeons always roll a large one, so it says nothing there
		if (const int roll = r[MapStat::MonsterAttackRating]; roll > 0 && kind != Kind::Dungeon) {
			const int on = HitChance(monsterAttackRating * (100 + roll) / 100, Defense(c, 0), monsterLevel, c.level);
			grade(MapStat::MonsterAttackRating, MoreHits(now, on), 15, 50);
		}
	}
	if (const int roll = r[MapStat::HitRecovery]; roll < 0) {
		const int before = RecoveryFrames(c.classId, c.hitRecovery), after = RecoveryFrames(c.classId, c.hitRecovery + roll);
		if (c.hitRecovery + roll < SlowestHitRecovery) {
			set(MapStat::HitRecovery, Colour::Purple);
		} else if (before > 0 && after > 0) {
			grade(MapStat::HitRecovery, after - before, 2, 4);
		}
	}
	return out;
}

// Every coloured roll of a map: the fixed limits and those of `c`, the stronger colour per roll. Null `c` or a
// character with no life (not read): the fixed limits only.
inline auto MapColoursFor(std::string_view code, const Map& map, const MapTables& tables, const Rolls& r, const Character* c)
    -> Colours {
	Colours out = DangerColours(code, map.kind, r);
	if (c != nullptr && c->maxLife256 > 0) {
		const int level = MonsterLevel(map, r);
		const Colours own = CharacterColours(map.kind, r, *c, level, MonsterToHit(tables, level));
		for (size_t i = 0; i < out.size(); ++i) {
			out[i] = std::max(out[i], own[i]);
		}
	}
	return out;
}

}  // namespace pd2rx::item_notes::maps
