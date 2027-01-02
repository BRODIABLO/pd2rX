// Host check of common/rare_bonus_walk.h: PD2's bonus roll for a rare that a Worldstone Shard made (BRODIABLO/Diablo#2086).
#include "rare_bonus_walk.h"

#include <cstdio>
#include <map>
#include <vector>

using pd2rx::rarebonus::Walk;

static int g_fail = 0;
static void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}

struct Row {
	int value;
	bool rare;
};

// The index of the row each of the 750 rolls gives, as counts; -1 is no bonus
static auto Spread(const std::vector<Row>& rows, int rolls) -> std::map<int, int> {
	std::map<int, int> counts;
	for (int n = 0; n < rolls; ++n) {
		Walk walk;
		int got = -1;
		for (int i = 0; got < 0 && i < static_cast<int>(rows.size()); ++i) {
			got = walk.Take(rows[i].value, rows[i].rare, [n] { return n; }) ? i : -1;
		}
		++counts[got];
	}
	return counts;
}

int main() {
	// PD2's body armor: roll row, rare, three socket rows, then bonuses up to 1000
	const std::vector<Row> armor {{0, false}, {250, true}, {370, false}, {440, false}, {500, false}, {1000, false}};
	const auto spread = Spread(armor, 750);
	Check(spread == std::map<int, int> {{2, 120}, {3, 70}, {4, 60}, {5, 500}}, "the rolls are 250-999 and a row needs a value above the roll");
	Check(spread.count(-1) == 0 && spread.count(1) == 0, "every roll gives a bonus, and never the rare row again");

	const std::vector<Row> twice {{250, true}, {250, true}, {1000, false}};
	Check(Spread(twice, 750) == std::map<int, int> {{2, 750}}, "a second rare row (the ethereal copy) rolls again and changes no odds");

	const std::vector<Row> before {{300, false}, {250, true}, {1000, false}};
	Check(Spread(before, 750).count(0) == 0, "a row ahead of the rare row is never the bonus");
	Check(Spread({{370, false}, {1000, false}}, 750) == std::map<int, int> {{-1, 750}}, "no rare row, no bonus");
	Check(Spread({{1000, true}, {1000, false}}, 10) == std::map<int, int> {{-1, 10}}, "a rare row at 1000 does not divide by zero");
	return g_fail == 0 ? 0 : 1;
}
