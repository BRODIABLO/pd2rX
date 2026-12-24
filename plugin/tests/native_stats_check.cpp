// Host self-check of core-events/maps/native_stats.h (#2361): the route table and the Cartographer-stat translation.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target native_stats_check
#include "maps/native_stats.h"
#include "maps/native_map_panel.h"

#include <cstdio>

using namespace native_stats;

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	const auto is = [](Out o, Route r, int32_t stat, int32_t layer, int32_t value) {
		return o.route == r && o.stat == stat && o.layer == layer && o.value == value;
	};

	// PD2's Divide, by port id
	check("monster life % to item_maxhp_percent", is(RouteOf(458, 0, 30), Route::Monster, 76, 0, 30));
	check("player resist to fireresist", is(RouteOf(481, 0, -20), Route::Player, 39, 0, -20));
	check("density to area slot 0", is(RouteOf(425, 0, 40), Route::Area, 0, 0, 40));
	check("area level to area slot 1", is(RouteOf(427, 0, 2), Route::Area, 1, 0, 2));
	check("phys-as-extra keeps its stat", is(RouteOf(486, 0, 15), Route::PhysAsExtra, 486, 0, 15));
	check("splash keeps its skill layer", is(RouteOf(480, 27521, 100), Route::Monster, 412, 27521, 100));
	check("ear drop routes to itself", is(RouteOf(405, 0, 5), Route::Monster, 405, 0, 5));
	check("map_force_event goes nowhere", RouteOf(553, 1, 1).route == Route::Elsewhere);
	check("corrupted goes nowhere", RouteOf(413, 0, 2).route == Route::Elsewhere);
	check("corruptor goes nowhere", RouteOf(414, 0, 1).route == Route::Elsewhere);
	check("legacy addxp to the player", is(RouteOf(85, 0, 5), Route::Player, 85, 0, 5));
	check("legacy mag% to the player", is(RouteOf(80, 0, 20), Route::Player, 80, 0, 20));
	check("legacy fire resist penalty to the player", is(RouteOf(39, 0, -10), Route::Player, 39, 0, -10));
	check("item_quantity goes nowhere", RouteOf(652, 0, 1).route == Route::Elsewhere);
	check("fixed layout goes nowhere", RouteOf(653, 0, 1).route == Route::Elsewhere);

	// Cartographer's stats on saved items
	check("564 map level as PD2's area level", is(RouteOf(564, 0, 1), Route::Area, 1, 0, 1));
	check("565 mon life as PD2's life %", is(RouteOf(565, 0, 25), Route::Monster, 76, 0, 25));
	check("567 fire res to fireresist", is(RouteOf(567, 0, 10), Route::Monster, 39, 0, 10));
	check("572 density as PD2's", is(RouteOf(572, 0, 30), Route::Area, 0, 0, 30));
	check("580 cold min as PD2's", is(RouteOf(580, 0, 5), Route::Monster, 54, 0, 5));
	check("615 fcr as PD2's", is(RouteOf(615, 0, 20), Route::Monster, 105, 0, 20));
	check("633 phys as cold as PD2's", is(RouteOf(633, 0, 10), Route::PhysAsExtra, 486, 0, 10));
	check("641 Stygian adds monstats 690", is(RouteOf(641, 0, 1), Route::Area, 3, 0, 690));
	check("650 splash level 1", is(RouteOf(650, 0, 1), Route::Monster, 412, 430 << 6 | 1, 100));
	check("651 splash level 2", is(RouteOf(651, 0, 1), Route::Monster, 412, 430 << 6 | 2, 100));
	check("624 uniques as PD2's rarity (area slot 2)", is(RouteOf(624, 0, 50), Route::Area, 2, 0, 50));
	check("625 extra groups goes nowhere", RouteOf(625, 0, 1).route == Route::Elsewhere);

	// The HUD groups old/new aliases and keeps the visible rewards on unidentified maps.
	using namespace native_map_panel;
	check("legacy and native Magic Find share one property", SameProperty({80, 0, 20}, {423, 0, 30}));
	check("different layered monster properties are distinct", !SameProperty({480, 1, 100}, {480, 2, 100}));
	check("unidentified reveals MF, XP and Item Quantity", ShowsRoll(DisplayRoute({423, 0, 30}), false) &&
	      ShowsRoll(DisplayRoute({426, 0, 5}), false) && ShowsRoll(DisplayRoute({652, 0, 10}), false));
	check("unidentified hides monster and player penalties", !ShowsRoll(DisplayRoute({458, 0, 30}), false) &&
	      !ShowsRoll(DisplayRoute({481, 0, -20}), false));
	check("corruption marker is not a property", !ShowsRoll(DisplayRoute({413, 0, 1}), true));

	std::string decorated = "\xEE\x81\xBE" "0Magic Find:" "\xFF" "c3";
	StripHudColors(decorated);
	check("map HUD uses widget color without embedded control bytes", decorated == "Magic Find:");

	// Table shape: each stat once, PD2 ids in their block, every translation lands on a routed stat
	bool once = true, inBlock = true, lands = true;
	for (const Routed& a : Routes) {
		inBlock = inBlock && a.stat >= Pd2First && a.stat <= Pd2Last;
		for (const Routed& b : Routes) {
			once = once && (&a == &b || a.stat != b.stat);
		}
	}
	for (const Translated& t : CartoStats) {
		inBlock = inBlock && t.from >= CartoFirst && t.from <= CartoLast;
		lands = lands && RouteOf(t.from, 0, 1).route != Route::Elsewhere;
		for (const Translated& u : CartoStats) {
			once = once && (&t == &u || t.from != u.from);
		}
	}
	check("each stat listed once", once);
	check("ids in their blocks", inBlock);
	check("every translation is applied somewhere", lands);
	check("86 of the 88 Cartographer stats translate", sizeof(CartoStats) / sizeof(CartoStats[0]) == 86);

	// The list a unit gets (BRODIABLO/Diablo#1576): main's 0x1038aa00 port, without engine types
	const auto value = [](const StatList& list, int32_t id, int32_t layer = 0) {
		for (int i = 0; i < list.count; ++i) {
			if (list.stats[i].id == id && list.stats[i].layer == layer) {
				return list.stats[i].value;
			}
		}
		return -999;
	};
	static StatList list;
	const ListStat players[] = {{39, 0, -20}, {76, 0, 10}, {80, 0, 0}, {39, 0, -30}};
	BuildList(players, 4, nullptr, list);
	check("a player's maxhp% stays a stat", list.count == 3 && value(list, 76) == 10);
	check("of two stats with one target the later one stays", value(list, 39) == -30);
	check("a value of 0 is stored as 1", value(list, 80) == 1);

	Fighter monster {10, 21, 10002, 10002};
	const ListStat monsters[] = {{76, 0, 17}, {486, 0, 50}, {485, 0, 1}, {488, 75, 10}, {412, 27521, 100}, {412, 27522, 100}};
	BuildList(monsters, 6, &monster, list);
	check("a monster's maxhp% scales its max life", monster.baseMaxLife == 11702 && value(list, 76) == -999 && value(list, 485) == 1);
	check("cold is a share of its damage, with the default length", value(list, 54) == 5 && value(list, 55) == 10 && value(list, 56) == 25);
	check("only the min damage goes from 0 to 1", value(list, 50) == 1 && value(list, 51) == 0);
	check("a length on the layer stays", value(list, 57) == 1 && value(list, 58) == 2 && value(list, 59) == 75);
	check("one stat keeps its layers apart", value(list, 412, 27521) == 100 && value(list, 412, 27522) == 100);

	Fighter twice {1, 1, 1500, 1000};  // 500 of the 1500 come from another list
	const ListStat both[] = {{76, 0, 100}, {76, 0, 100}};
	BuildList(both, 2, &twice, list);
	check("two maxhp% compound on the life the monster shows", twice.baseMaxLife == 7000 && twice.maxLife == 7500);
	check("max life stops at the game's limit", ScaledMaxLife(0x7fffff00, 100) == 0x7fffffff);

	ListStat many[MaxEntries];
	for (int i = 0; i < MaxEntries; ++i) {
		many[i] = {100 + i, 0, i + 1};
	}
	BuildList(many, MaxEntries, nullptr, list);
	check("every routed stat of a full list is kept", list.count == MaxEntries && value(list, 163) == 64);

	std::printf("%s\n", fail == 0 ? "native_stats_check: all passed" : "native_stats_check: FAILED");
	return fail == 0 ? 0 : 1;
}
