// Host self-check of common/item_notes/map_*.h (BRODIABLO/Diablo#1538): the map danger limits on both sides, the boss
// damage lines and the two experience lines on fixture tables. With pd2rX's excel folder as its argument it also prints
// the two worked examples of docs/features/map-notes.md from the real tables.
#include "item_notes/map_boss.h"
#include "item_notes/map_character.h"
#include "item_notes/map_clears.h"
#include "item_notes/map_danger.h"
#include "item_notes/map_value.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

using namespace pd2rx::item_notes::maps;
using S = MapStat;
using C = Colour;

static int g_fail = 0;
static void check(const std::string& name, bool ok) {
	if (!ok) {
		std::printf("FAIL  %s\n", name.c_str());
		++g_fail;
	}
}
static auto near(double a, double b) -> bool { return std::fabs(a - b) < 0.0005; }

static auto With(std::initializer_list<std::pair<S, int>> list) -> Rolls {
	Rolls r;
	for (const auto& [s, v] : list) {
		r[s] = v;
	}
	return r;
}
static auto Of(const Rolls& r, S s, Kind kind = Kind::Tier1, std::string_view code = "m01") -> C {
	return DangerColours(code, kind, r)[static_cast<size_t>(s)];
}

// BRODIABLO/Diablo#1799: each limit at its value and one point below
static void CharacterLimits() {
	Character c {.classId = 3, .level = 90, .maxLife256 = 1000 * 256, .fireRes = 75, .coldRes = 75, .lightRes = 75,
	             .baseDefense = 5000};
	const auto of = [&](S s, int roll, Kind kind = Kind::Tier1, const Character* who = nullptr) {
		return CharacterColours(kind, With({{s, roll}}), who ? *who : c, 87, 4180)[static_cast<size_t>(s)];
	};
	// drain: 1000 life, 25 frames a second
	Character drain = c;
	drain.maxLife256 = 25 * 150 * 10;
	check("drain: 150 s is plain", of(S::LifeDrain, -10, Kind::Tier1, &drain) == C::None);
	drain.maxLife256 -= 1;
	check("drain: under 150 s is red", of(S::LifeDrain, -10, Kind::Tier1, &drain) == C::Red);
	drain.maxLife256 = 25 * 90 * 10;
	check("drain: 90 s is red", of(S::LifeDrain, -10, Kind::Tier1, &drain) == C::Red);
	drain.maxLife256 -= 1;
	check("drain: under 90 s is purple", of(S::LifeDrain, -10, Kind::Tier1, &drain) == C::Purple);
	drain.replenish = 10;
	check("drain: replenish life covers it", of(S::LifeDrain, -10, Kind::Tier1, &drain) == C::None);
	// resistances at the cap
	check("res: 4 lost is plain", of(S::FireRes, -4) == C::None);
	check("res: 5 lost is red", of(S::ColdRes, -5) == C::Red);
	check("res: 14 lost is red", of(S::LightRes, -14) == C::Red);
	check("res: 15 lost is purple", of(S::FireRes, -15) == C::Purple);
	check("res: 9 lost is plain on a dungeon", of(S::FireRes, -9, Kind::Dungeon) == C::None);
	check("res: 10 lost is red on a dungeon", of(S::FireRes, -10, Kind::Dungeon) == C::Red);
	check("res: overcap soaks the roll", ResistLost(95, 0, -20, 0) == 0 && ResistLost(95, 0, -25, 0) == 5);
	check("res: the map's maximum lowers the cap", ResistLost(80, 0, -10, -5) == 0);
	check("res: no cap is over 90", ResistLost(95, 30, -5, 0) == 0 && ResistLost(95, 30, -10, 0) == 5);
	// +30 maximum and 90 resistance as the game stores them: core-rules holds the maximum stat at 15, and a map takes 10 off.
	// The maximum stays 90 there, so a roll costs its full value
	const auto wearer = [](int map) {
		const auto stored = [map](int stat) { return stat >= 39 && stat <= 44 ? (stat % 2 != 0 ? 190 : 30 + map) : 0; };
		const auto limited = [stored](int stat) { return stat >= 39 && stat <= 44 && stat % 2 == 0 ? std::min(stored(stat), 15) : stored(stat); };
		const auto fromMap = [map](int stat) { return stat >= 39 && stat <= 44 && stat % 2 == 0 ? map : 0; };
		Character who = CharacterStats(limited, stored);
		who.fireRes += HellResistPenalty;
		who.coldRes += HellResistPenalty;
		who.lightRes += HellResistPenalty;
		return WithoutMap(who, CharacterStats(fromMap, fromMap));
	};
	for (const int inside : {0, -10, -20}) {
		const Character who = wearer(inside);
		const auto on = [&](int roll, S stat) {
			return CharacterColours(Kind::Tier1, With({{stat, roll}, {S::MaxFireRes, -10}, {S::MaxColdRes, -10}, {S::MaxLightRes, -10}}),
			                        who, 87, 4180)[static_cast<size_t>(stat)];
		};
		const std::string where = "max res +30, in a map of " + std::to_string(inside) + ": ";
		check(where + "the whole maximum is read", who.maxFireRes == 30 && who.maxColdRes == 30 && who.maxLightRes == 30);
		for (const S stat : {S::FireRes, S::ColdRes, S::LightRes}) {
			check(where + "-4 is plain", on(-4, stat) == C::None);
			check(where + "-14 is red", on(-14, stat) == C::Red);
			check(where + "-15 is purple", on(-15, stat) == C::Purple);
		}
	}
	// the game stops at -100
	check("res: -95 with -15 loses 5", ResistLost(-95, 0, -15, 0) == 5);
	check("res: -100 loses nothing", ResistLost(-100, 0, -15, 0) == 0 && ResistLost(-130, 0, -15, 0) == 0);
	check("res: -85 with -15 loses 15", ResistLost(-85, 0, -15, 0) == 15);
	Character bare = c;
	bare.fireRes = bare.coldRes = bare.lightRes = -95;
	check("res: -95 with -15 is red", of(S::FireRes, -15, Kind::Tier1, &bare) == C::Red);
	// defense and attack rating: the smallest roll that reaches each limit, and the one below it
	const auto first = [&](S s, int sign, C colour) {
		for (int v = 1; v < 400; ++v) {
			if (of(s, sign * v) == colour) {
				return v;
			}
		}
		return 0;
	};
	const int now = HitChance(4180, 5000, 87, 90);
	const auto defHits = [&](int roll) { return MoreHits(now, HitChance(4180, 5000 * (100 - roll) / 100, 87, 90)); };
	const auto arHits = [&](int roll) { return MoreHits(now, HitChance(4180 * (100 + roll) / 100, 5000, 87, 90)); };
	for (const auto& [limit, colour] : {std::pair {15, C::Red}, std::pair {50, C::Purple}}) {
		const int d = first(S::PlayerDefense, -1, colour), a = first(S::MonsterAttackRating, 1, colour);
		check("defense: colour starts at the limit", d > 1 && defHits(d) >= limit && defHits(d - 1) < limit);
		check("attack rating: colour starts at the limit", a > 1 && arHits(a) >= limit && arHits(a - 1) < limit);
	}
	check("attack rating: plain on a dungeon", of(S::MonsterAttackRating, 100, Kind::Dungeon) == C::None);
	// hit recovery: a Paladin with none has 10 frames
	check("fhr: frames", RecoveryFrames(3, 0) == 10 && RecoveryFrames(1, 0) == 16 && RecoveryFrames(7, 0) == 14 && RecoveryFrames(8, 0) == 0);
	for (const auto& [lost, colour] : {std::pair {2, C::Red}, std::pair {4, C::Purple}}) {
		const int v = first(S::HitRecovery, -1, colour);
		check("fhr: colour starts at the frames lost",
		      v > 1 && RecoveryFrames(3, -v) - 10 >= lost && RecoveryFrames(3, 1 - v) - 10 < lost);
	}
	check("fhr: -35 is purple", of(S::HitRecovery, -35) == C::Purple);
	// -36 or lower is the worst case; the recovery formula divides by zero at -120
	for (int classId = 0; classId < 8; ++classId) {
		Character any = c;
		any.classId = classId;
		for (const int roll : {-36, -40, -60, -119, -120, -121, -200}) {
			check("fhr: class " + std::to_string(classId) + " is purple on a total of " + std::to_string(roll),
			      of(S::HitRecovery, roll, Kind::Tier1, &any) == C::Purple);
		}
	}
	Character fast = c;
	fast.hitRecovery = 25;
	check("fhr: -60 is purple on a total of -35", of(S::HitRecovery, -60, Kind::Tier1, &fast) == C::Purple);
	fast.hitRecovery = 24;
	check("fhr: -60 is purple on a total of -36", of(S::HitRecovery, -60, Kind::Tier1, &fast) == C::Purple);
	// a character whose only resistance is the quest reward of the three difficulties (+30)
	Character quest = c;
	quest.fireRes = quest.coldRes = quest.lightRes = 30 + HellResistPenalty;
	check("res: quest reward alone, 4 lost is plain", of(S::FireRes, -4, Kind::Tier1, &quest) == C::None);
	check("res: quest reward alone, 5 lost is red", of(S::ColdRes, -5, Kind::Tier1, &quest) == C::Red);
	check("res: quest reward alone, 15 lost is purple", of(S::LightRes, -15, Kind::Tier1, &quest) == C::Purple);
	// the defense roll adds to the character's own percents, as the game does
	const auto defense = [](int base, int percent, int override, int roll) {
		return Defense({.baseDefense = base, .defensePercent = percent, .defenseOverride = override}, roll);
	};
	check("defense: measured beside the character screen", defense(54 + 28 / 4, 0, 0, 0) == 61 && defense(18 + 25 / 4, 0, 0, 0) == 24);
	check("defense: own percent 0", defense(5000, 0, 0, -40) == 3000);
	check("defense: own percent +100", defense(5000, 100, 0, 0) == 10000 && defense(5000, 100, 0, -40) == 8000);
	check("defense: own percent +220", defense(5000, 220, 0, 0) == 16000 && defense(5000, 220, 0, -40) == 14000);
	check("defense: a negative own percent", defense(5000, -50, 0, 0) == 2500 && defense(5000, -50, 0, -40) == 500);
	check("defense: the percent's points round toward zero", defense(101, -50, 0, 0) == 51);
	check("defense: a total under -100 is negative", defense(5000, -80, 0, -40) == -1000);
	check("defense: a negative base", defense(-100, 50, 0, 0) == -50);
	check("defense: the override comes last", defense(5000, 100, -25, 0) == 7500 && defense(5000, 100, -25, -40) == 6000);
	// the limits of a Barbarian with 6829 defense and Iron Skin's percents, on a T1 map
	const auto firstOf = [&](S s, int sign, C colour, const Character& who) {
		int v = 1;
		while (v < 1000 && of(s, sign * v, Kind::Tier1, &who) != colour) {
			++v;
		}
		return v;
	};
	for (const int percent : {0, 100, 220, -30}) {
		Character barbarian = c;
		barbarian.baseDefense = 6829;
		barbarian.defensePercent = percent;
		const int today = 6829 + 6829 * percent / 100, at = HitChance(4180, today, 87, 90);
		for (const auto& [limit, colour] : {std::pair {15, C::Red}, std::pair {50, C::Purple}}) {
			const int d = firstOf(S::PlayerDefense, -1, colour, barbarian), a = firstOf(S::MonsterAttackRating, 1, colour, barbarian);
			const auto hits = [&](int roll) { return MoreHits(at, HitChance(4180, 6829 + 6829 * (percent - roll) / 100, 87, 90)); };
			const auto rated = [&](int roll) { return MoreHits(at, HitChance(4180 * (100 + roll) / 100, today, 87, 90)); };
			const std::string who = " with own percent " + std::to_string(percent);
			check("defense: colour starts at the limit" + who, d > 1 && hits(d) >= limit && hits(d - 1) < limit);
			check("attack rating: colour starts at the limit" + who, a > 1 && rated(a) >= limit && rated(a - 1) < limit);
		}
	}
	// PD2's chance to hit goes from 89 to 100 here (12 % more hits); D2R's formula says 15 % more
	Character thin = c;
	thin.baseDefense = 900;
	check("defense: -74 % is plain under PD2's chance to hit", of(S::PlayerDefense, -74, Kind::Tier1, &thin) == C::None);
	// inside a map: its penalties are left out, so a hovered map gets the colour it has in town
	const Character none {.maxLife256 = 0};
	Character inMap = c;  // a Paladin with 40 recovery inside a -40 map
	inMap.hitRecovery = 0;
	Character own = WithoutMap(inMap, {.hitRecovery = -40});
	check("current map: -20 recovery is plain on an own 40", of(S::HitRecovery, -20, Kind::Tier1, &own) == C::None);
	inMap = c;  // an own 95 inside a map of -30 and -5 maximum: still over the cap of 75
	inMap.fireRes = 65;
	inMap.maxFireRes = -5;
	own = WithoutMap(inMap, {.fireRes = -30, .maxFireRes = -5});
	check("current map: resistance over the cap soaks -20", of(S::FireRes, -20, Kind::Tier1, &own) == C::None);
	check("current map: resistance over the cap, -25 is red", of(S::FireRes, -25, Kind::Tier1, &own) == C::Red);
	inMap.coldRes = -105;  // an own -90 inside a -15 map, under the game's floor
	own = WithoutMap(inMap, {.coldRes = -15});
	check("current map: the floor comes after", of(S::ColdRes, -15, Kind::Tier1, &own) == C::Red);
	Character shout = c;  // Shout's 215 percent, on its own and inside a -60 map
	shout.baseDefense = 6829;
	shout.defensePercent = 215;
	inMap = shout;
	inMap.defensePercent = 155;
	own = WithoutMap(inMap, {.defensePercent = -60});
	const int shoutRed = firstOf(S::PlayerDefense, -1, C::Red, shout);
	check("current map: defense percent with a skill", shoutRed != firstOf(S::PlayerDefense, -1, C::Red, inMap) &&
	                                                       firstOf(S::PlayerDefense, -1, C::Red, own) == shoutRed);
	check("current map: a life drain is left out", WithoutMap({.replenish = -170}, {.replenish = -200}).replenish == 30);
	check("current map: nothing changes outside one", WithoutMap(shout, none) == shout && WithoutMap(quest, none) == quest);
	check("character limits: none on treacherous maps",
	      CharacterColours(Kind::Tier1, With({{S::FireRes, -20}, {S::Treacherous, 1}}), c, 87, 4180) == Colours {});
}

static void Danger() {
	const Kind all[] = {Kind::Tier1, Kind::Tier2, Kind::Tier3, Kind::Dungeon, Kind::Unique};
	for (const Kind k : all) {
		check("crush 14", Of(With({{S::Crush, 14}}), S::Crush, k) == C::None);
		check("crush 15", Of(With({{S::Crush, 15}}), S::Crush, k) == C::Red);
		check("crush 24", Of(With({{S::Crush, 24}}), S::Crush, k) == C::Red);
		check("crush 25", Of(With({{S::Crush, 25}}), S::Crush, k) == C::Purple);
		check("deadly 3", Of(With({{S::Deadly, 3}}), S::Deadly, k) == C::None);
		check("deadly 4", Of(With({{S::Deadly, 4}}), S::Deadly, k) == C::Red);
		check("deadly 9", Of(With({{S::Deadly, 9}}), S::Deadly, k) == C::Red);
		check("deadly 10", Of(With({{S::Deadly, 10}}), S::Deadly, k) == C::Purple);
		check("cast 19", Of(With({{S::MonsterIas, 19}, {S::MonsterFcr, 19}}), S::MonsterIas, k) == C::None);
		check("cast 20", Of(With({{S::MonsterIas, 20}, {S::MonsterFcr, 20}}), S::MonsterFcr, k) == C::Red);
		check("phys 15", Of(With({{S::PhysDamage, 15}}), S::PhysDamage, k) == C::Red);
		check("dr -4", Of(With({{S::DamageResist, -4}}), S::DamageResist, k) == C::None);
		check("dr -5", Of(With({{S::DamageResist, -5}}), S::DamageResist, k) == C::Red);
		check("dr -14", Of(With({{S::DamageResist, -14}}), S::DamageResist, k) == C::Red);
		check("dr -15", Of(With({{S::DamageResist, -15}}), S::DamageResist, k) == C::Purple);
		check("speed -19", Of(With({{S::PlayerIas, -19}, {S::PlayerFcr, -19}}), S::PlayerFcr, k) == C::Red);
		check("speed -20", Of(With({{S::PlayerIas, -20}, {S::PlayerFcr, -20}}), S::PlayerIas, k) == C::Purple);
		check("faster player", Of(With({{S::PlayerIas, 30}, {S::PlayerFcr, 30}}), S::PlayerIas, k) == C::None);
		const auto maxres = [](int v) {
			return With({{S::MaxFireRes, v}, {S::MaxLightRes, v}, {S::MaxColdRes, v}, {S::MaxPoisonRes, v}});
		};
		check("max res -2", Of(maxres(-2), S::MaxFireRes, k) == C::None);
		check("max res -3", Of(maxres(-3), S::MaxPoisonRes, k) == C::Red);
	}
	check("phys 10 to 14 only on uncorrupted tier maps",
	      Of(With({{S::PhysDamage, 9}}), S::PhysDamage) == C::None && Of(With({{S::PhysDamage, 10}}), S::PhysDamage) == C::Red &&
	          Of(With({{S::PhysDamage, 14}, {S::Corrupted, 80}}), S::PhysDamage) == C::None &&
	          Of(With({{S::PhysDamage, 14}}), S::PhysDamage, Kind::Unique) == C::None);
	check("life 14", Of(With({{S::MaxLife, 14}}), S::MaxLife) == C::None);
	check("life 15", Of(With({{S::MaxLife, 15}}), S::MaxLife) == C::Red);
	check("life 24 corrupted", Of(With({{S::MaxLife, 24}, {S::Corrupted, 80}}), S::MaxLife) == C::None);
	check("life 25 corrupted", Of(With({{S::MaxLife, 25}, {S::Corrupted, 80}}), S::MaxLife) == C::Red);
	check("life 24 unique", Of(With({{S::MaxLife, 24}}), S::MaxLife, Kind::Unique) == C::None);
	check("life 25 unique", Of(With({{S::MaxLife, 25}}), S::MaxLife, Kind::Unique) == C::Red);
	check("life on a dungeon", Of(With({{S::MaxLife, 40}}), S::MaxLife, Kind::Dungeon) == C::None);

	const Rolls two = With({{S::ExtraLight, 1}, {S::ExtraFire, 1}});
	const Rolls twoPoison = With({{S::ExtraPoison, 1}, {S::ExtraFire, 1}, {S::Corrupted, 80}});
	Rolls three = With({{S::ExtraLight, 1}, {S::ExtraFire, 1}, {S::ExtraCold, 1}});
	check("one kind", Of(With({{S::ExtraFire, 99}}), S::ExtraFire) == C::None);
	check("two kinds", Of(two, S::ExtraLight) == C::Red && Of(two, S::ExtraFire) == C::Red);
	check("two kinds colour no other line", Of(two, S::ExtraCold) == C::None);
	check("two kinds on a unique", Of(two, S::ExtraFire, Kind::Unique) == C::None);
	check("corrupted pair with poison", Of(twoPoison, S::ExtraFire) == C::None);
	check("three kinds", Of(three, S::ExtraCold, Kind::Unique) == C::Red);
	three[S::ExtraMagic] = 1;
	three[S::Treacherous] = 1;
	check("four kinds", Of(three, S::ExtraMagic) == C::Purple);

	for (const S s : {S::Dolls, S::Souls, S::Succubus, S::Minions}) {
		check("added monsters purple", Of(With({{s, 690}}), s) == C::Purple && Of(With({{s, 690}}), s, Kind::Unique) == C::Purple);
		check("added monsters on a dungeon", Of(With({{s, 690}}), s, Kind::Dungeon) == C::None);
	}
	check("horde red", Of(With({{S::Horde, 698}}), S::Horde) == C::Red);
	check("native souls", Of(With({{S::Souls, 935}}), S::Souls, Kind::Tier2, "m10") == C::Red);
	check("native succubus", Of(With({{S::Succubus, 902}}), S::Succubus, Kind::Tier3, "m18") == C::Red);
	check("vampires", Of(With({{S::Vampires, 1187}}), S::Vampires) == C::None);
	check("extra boss", Of(With({{S::ExtraBoss, 1}}), S::ExtraBoss, Kind::Tier3, "m09") == C::Red);
	check("extra boss elsewhere", Of(With({{S::ExtraBoss, 1}}), S::ExtraBoss) == C::None);
	check("pierce 29", Of(With({{S::Pierce, 29}}), S::Pierce) == C::None);
	check("pierce 30", Of(With({{S::Pierce, 30}}), S::Pierce) == C::Red);
	check("pierce elsewhere", Of(With({{S::Pierce, 99}}), S::Pierce, Kind::Tier3, "m09") == C::None);

	const Rolls ear = With({{S::Treacherous, 1}, {S::PlayerIas, -30}, {S::PlayerFcr, -30}, {S::Crush, 30}, {S::Pierce, 90}});
	check("treacherous keeps crush", Of(ear, S::Crush) == C::Purple);
	check("treacherous hides speed and pierce", Of(ear, S::PlayerIas) == C::None && Of(ear, S::Pierce) == C::None);
	Rolls quiet = With({{S::Density, 200}, {S::Rarity, 90}, {S::AddXp, 40}, {S::AreaLevel, 2}, {S::Corrupted, 84}});
	for (const C c : DangerColours("m01", Kind::Tier1, quiet)) {
		check("no other line changes", c == C::None);
	}
}

static void Boss() {
	const std::string lead(pd2::corruption_lines::Lead);
	check("boss line, each element in its Immunities colour",
	      BossLine("m02") == "Boss damage: " + lead + "1Fire" + lead + "0 / " + lead + "3Cold");
	check("no boss", BossLine("m14").empty() && BossLine("m37").empty() && BossLine("rin").empty());
	int lines = 0;
	for (int i = 1; i <= 40; ++i) {
		char code[4];
		std::snprintf(code, sizeof(code), "m%02d", i);
		lines += !BossLine(code).empty();
	}
	check("38 of the 40 maps have a line", lines == 38);
}

static auto Fixture() -> MapTables {
	return ParseMapTables(
	    "code\ttype\tlen\nm01\tt1m\t10\nm02\tt2m\t11\nm03\tt3m\t12\nm30\tt4m\t12\nm33\tt5m\t12\nrin\tring\t0\n",
	    "Id\tMonLvlEx(H)\tnmon1\tnmon2\n10\t87\ta\tb\n11\t88\ta\tb\n12\t89\ta\tb\n",
	    "Id\tExp(H)\tRarity\tMinGrp\tMaxGrp\nz\t0\t0\t0\t0\nExpansion\na\t100\t1\t2\t2\nb\t100\t1\t2\t2\nbig\t300\t1\t2\t2\n",
	    "Level\tL-XP(H)\n87\t1000\n88\t1100\n89\t1200\n90\t1300\n91\t1400\n",
	    "Level\tExpRatio\nMaxLvl\t10\n80\t512\n87\t1024\n88\t1024\n98\t6\n");
}

static void Value() {
	const MapTables t = Fixture();
	check("fixture maps", t.maps.size() == 5 && t.byRow.size() == 4);
	const Rolls none;
	const Rolls rolls = With({{S::Density, 50}, {S::Rarity, 25}, {S::AddXp, 10}});
	// (0.44 * 1.5 + 0.56 * 1.25) * 1.1
	for (const char* code : {"m01", "m02", "m03", "m30"}) {
		check("density, rarity and xp", near(RollsValue(t, {}, code, rolls).value_or(0), 1.496));
		check("no experience roll", !RollsValue(t, {}, code, With({{S::Crush, 20}})));
		check("corrupted", !RollsValue(t, {}, code, With({{S::Density, 50}, {S::Corrupted, 84}})));
	}
	check("unique", !RollsValue(t, {}, "m33", rolls));
	check("area level by tier", near(*RollsValue(t, {}, "m01", With({{S::AreaLevel, 1}})), 1.1) &&
	                                near(*RollsValue(t, {}, "m02", With({{S::AreaLevel, 1}})), 12.0 / 11) &&
	                                near(*RollsValue(t, {}, "m03", With({{S::AreaLevel, 2}})), 14.0 / 12));
	// pool of 100s plus a 300 (monstats row 3): (100 + 100 + 300) / 3 / 100
	check("added monster", near(*RollsValue(t, {}, "m01", With({{S::Horde, 3}})), 5.0 / 3));
	check("fortify halves monsters and doubles experience", near(*RollsValue(t, {}, "m01", With({{S::Fortify, 50}})), 1.0));
	// BRODIABLO/Diablo#2051: the map's own pack share where it has clear data, PackShare on a dungeon and without data
	const ClearTable shares {{"m01", {100, 10, 6, 4, 20}}, {"m02", {100, 10, 2, 1, 4}}};
	const double high = (6 * 3 + 24 * 5) / (70 + 6 * 3 + 24 * 5.0), low = (2 * 3 + 5 * 5) / (93 + 2 * 3 + 5 * 5.0);
	const Rolls dense = With({{S::Density, 50}}), rare = With({{S::Rarity, 50}});
	for (const auto& [code, share] : {std::pair {"m01", high}, std::pair {"m02", low}, std::pair {"m30", PackShare},
	                                  std::pair {"m03", PackShare}}) {
		check(std::string(code) + " density share", near(*RollsValue(t, shares, code, dense), 1.5 - 0.5 * share));
		check(std::string(code) + " rarity share", near(*RollsValue(t, shares, code, rare), 1.0 + 0.5 * share));
	}
	check("line", RollsLine(1.716) == "1.72x Experience" && LevelLine(2.5612, 98) == "~2.6x at Level 98" &&
	                LevelLine(1.0, 80) == "~1.0x at Level 80");

	check("penalty below the monster", near(LevelPenalty(t, 87, 89), 87.0 / 89));
	check("penalty 5 above", near(LevelPenalty(t, 87, 82), 1.0));
	check("penalty 6 above", near(LevelPenalty(t, 88, 82), 0.81));
	check("penalty 10 above", near(LevelPenalty(t, 88, 78), 0.05));
	check("exp ratio", near(LevelPenalty(t, 80, 80), 0.5));

	const Viewer viewer {87, 0};
	ClearTable clears {{"m01", {100, 10}}, {"m02", {100, 10}}, {"m03", {100, 10}}, {"m30", {100, 10}}, {"m33", {200, 10}}};
	const double plain[] = {1000 * 1.0, 1100 * 87.0 / 88, 1200 * 87.0 / 89};
	const double average = (plain[0] + plain[1] + plain[2]) / 3;
	check("plain T1", near(*LevelValue(t, clears, "m01", none, viewer), plain[0] / average));
	check("plain T2", near(*LevelValue(t, clears, "m02", none, viewer), plain[1] / average));
	check("plain T3", near(*LevelValue(t, clears, "m03", none, viewer), plain[2] / average));
	check("dungeon", near(*LevelValue(t, clears, "m30", none, viewer), plain[2] / average));
	check("unique shows", near(*LevelValue(t, clears, "m33", none, viewer), 2 * plain[2] / average));
	check("corrupted shows", near(*LevelValue(t, clears, "m01", With({{S::Density, 100}, {S::Corrupted, 84}}), viewer),
	                              2.0 * plain[0] / average));
	check("own experience dilutes the map's", near(*LevelValue(t, clears, "m01", With({{S::AddXp, 50}}), Viewer {87, 100}),
	                                              1.25 * plain[0] / average));
	check("outside 80 to 98", !LevelValue(t, clears, "m01", none, Viewer {79, 0}) && !LevelValue(t, clears, "m01", none, Viewer {99, 0}));

	// 70 normal, 6 champions (x3, 2 levels up), 4 uniques and 20 minions (x5, 3 levels up)
	clears["m01"] = {.monsters = 100, .pathTiles = 10, .champions = 6, .uniques = 4, .minions = 20};
	const auto mixed = [&](int level, double normal, double packs) {
		const double mine = 10 * (normal * 70 * LevelPenalty(t, level, 87) +
		                          packs * (18 * LevelPenalty(t, level, 89) + 120 * LevelPenalty(t, level, 90)));
		const double own = 10 * (70 * LevelPenalty(t, level, 87) + 18 * LevelPenalty(t, level, 89) + 120 * LevelPenalty(t, level, 90));
		return mine / ((own + 1100 * LevelPenalty(t, level, 88) + 1200 * LevelPenalty(t, level, 89)) / 3);
	};
	check("champions and uniques", near(*LevelValue(t, clears, "m01", none, viewer), mixed(87, 1, 1)));
	check("their own level penalty", near(*LevelValue(t, clears, "m01", none, Viewer {96, 0}), mixed(96, 1, 1)));
	const double withPacks = 10 * (70 + 18 * 87.0 / 89 + 120 * 87.0 / 90) + plain[1] + plain[2];
	check("they count in the average", near(*LevelValue(t, clears, "m03", none, viewer), 3 * plain[2] / withPacks));
	check("density is the normal monsters'", near(*LevelValue(t, clears, "m01", With({{S::Density, 100}}), viewer), mixed(87, 2, 1)));
	check("rarity is the packs'", near(*LevelValue(t, clears, "m01", With({{S::Rarity, 100}}), viewer), mixed(87, 1, 2)));
	clears.erase("m02");
	check("missing T1-T3 data", !LevelValue(t, clears, "m01", none, viewer));
}

// BRODIABLO/Diablo#2087: the mean experience counts each member's own minion party, as the populator makes it
static void Parties() {
	const MapTables t = ParseMapTables(
	    "code\ttype\tlen\nm01\tt1m\t10\nm02\tt2m\t11\n",
	    "Id\tMonLvlEx(H)\tnmon1\tnmon2\n10\t87\tshaman\ta\n11\t87\ta\tfallen\n",
	    "Id\tBaseId\tExp(H)\tRarity\tMinGrp\tMaxGrp\tPartyMin\tPartyMax\tminion1\tminion2\n"
	    "a\ta\t100\t1\t2\t2\t\t\t\t\n"
	    "shaman\tshaman\t200\t1\t1\t1\t2\t4\tfallen\t\n"
	    "fallen\tfallen1\t40\t1\t3\t5\t1\t3\tfallen\tbig\n"
	    "big\tbig\t60\t1\t1\t1\t\t\t\t\n",
	    "Level\tL-XP(H)\n87\t1000\n", "Level\tExpRatio\n87\t1024\n");
	// m01: a shaman with 3 fallen (200 + 3 * 40 in 4 monsters) and a group of 2 plain ones (200 in 2)
	// m02: the plain group, and one fallen leader (3 to 5 ignored) with 2 minions, half of each kind (40 + 2 * 50 in 3)
	const ClearData clear {.monsters = 100, .pathTiles = 10};
	const Viewer viewer {87, 0};
	check("parties in the mean experience",
	      near(PerTile(t, t.maps.at("m01"), clear, Rolls {}, viewer), 10 * (520.0 / 6) / 100 * 1000));
	check("one fallen leader, both minion kinds",
	      near(PerTile(t, t.maps.at("m02"), clear, Rolls {}, viewer), 10 * (340.0 / 5) / 100 * 1000));
}

static auto Read(const std::string& path) -> std::string {
	std::ifstream in(path, std::ios::binary);
	std::ostringstream out;
	out << in.rdbuf();
	return out.str();
}

// The real tables: every map resolves, and the worked examples
static void Real(const std::string& excel) {
	const std::string misc = Read(excel + "/misc.txt"), levels = Read(excel + "/levels.txt"),
	                  monstats = Read(excel + "/monstats.txt"), monlvl = Read(excel + "/monlvl.txt"),
	                  experience = Read(excel + "/experience.txt");
	const MapTables t = ParseMapTables(misc, levels, monstats, monlvl, experience);
	check("every map stat is in itemstatcost", ParseMapStatIds(Read(excel + "/itemstatcost.txt")).size() == MapStats + std::size(WideStatNames));
	check("40 maps", t.maps.size() == 40);
	for (const auto& [code, map] : t.maps) {
		check(code + " has monsters and a level", !map.pool.empty() && map.areaLevel >= 87);
	}
	const Rolls first = With({{S::Density, 33}, {S::Rarity, 35}, {S::AddXp, 11}});
	const Rolls second = With({{S::Density, 100}, {S::Rarity, 55}, {S::AddXp, 20}, {S::Souls, 935}});
	std::printf("m01 %.3f\nm07 %.3f\n", *RollsValue(t, MapClears, "m01", first), *RollsValue(t, MapClears, "m07", second));
}

int main(int argc, char** argv) {
	Danger();
	CharacterLimits();
	Boss();
	Value();
	Parties();
	if (argc > 1) {
		Real(argv[1]);
	}
	std::printf(g_fail == 0 ? "map notes: ok\n" : "map notes: %d failed\n", g_fail);
	return g_fail != 0;
}
