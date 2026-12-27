#include "cube_leftover.h"
#include "cube_reroll.h"

namespace {

// BRODIABLO/Diablo#1890. Sockets asked for: the row's range (Harlequin Crest rolls 1), one when it rolls none
static_assert(pd2::reroll::SocketsToMake(0, {}) == 0 && pd2::reroll::SocketsToMake(1, {}) == 1 && pd2::reroll::SocketsToMake(3, {}) == 1);
static_assert(pd2::reroll::SocketsToMake(2, {1, 1}) == 1 && pd2::reroll::SocketsToMake(2, {1, 3}) == 2 &&
              pd2::reroll::SocketsToMake(0, {1, 2}) == 1 && pd2::reroll::SocketsToMake(4, {2, 3}) == 3);
// An upgraded unique and every set item get their row put on; a unique on its own base does not
static_assert(!pd2::reroll::NeedsRowPutOn(false, 7, 7) && pd2::reroll::NeedsRowPutOn(false, 7, 8) &&
              pd2::reroll::NeedsRowPutOn(true, 7, 7) && pd2::reroll::NeedsRowPutOn(true, 7, 8));
// The blank: outside the Chronicle, not carry1, on another base
static_assert(pd2::reroll::MakesBlank(8, 7, 9) && !pd2::reroll::MakesBlank(8, 9, 9) && !pd2::reroll::MakesBlank(12, 7, 9) &&
              !pd2::reroll::MakesBlank(1, 7, 9) && !pd2::reroll::MakesBlank(8, 0, 9));
// Nothing is paid for another row, another base, lost sockets or an item with no bonuses
constexpr pd2::reroll::Identity Goblin {7, 100, 8, 1};
static_assert(pd2::reroll::SameItem(Goblin, Goblin, true, 7) && !pd2::reroll::SameItem(Goblin, Goblin, true, 0) &&
              pd2::reroll::SameItem(Goblin, Goblin, false, 0) && !pd2::reroll::SameItem(Goblin, {5, 100, 8, 1}, true, 7) &&
              !pd2::reroll::SameItem(Goblin, {7, 101, 8, 1}, true, 7) && !pd2::reroll::SameItem(Goblin, {7, 100, 7, 1}, true, 7) &&
              !pd2::reroll::SameItem(Goblin, {7, 100, 8, 0}, true, 7) && pd2::reroll::SameItem({7, 100, 8, 0}, Goblin, true, 7));
static_assert(!pd2::reroll::SameItem(Goblin, Goblin, true, 2, 2) && pd2::reroll::SameItem(Goblin, Goblin, true, 3, 2) &&
              pd2::reroll::SameItem(Goblin, Goblin, false, 2, 2));

using namespace pd2::reroll;

// The new item's own stats after the reroll: the fresh roll plus what Missing adds
constexpr auto After(OwnStats old, OwnStats fresh) -> OwnStats {
	const OwnStats add = Missing(old, fresh);
	return {fresh.requirements + add.requirements, fresh.indestructible + add.indestructible, fresh.shiny + add.shiny};
}

constexpr auto OwnOf(uint32_t stat, int32_t value) -> OwnStats {
	OwnStats own;
	own.Add(stat, value);
	return own;
}

// Base values are replaced, never added to
static_assert(KeptBase({412, 60, 13}, {398, 60, 60}, 60) == BaseStats {412, 60, 13});
static_assert(KeptBase({0, 40, 7}, {0, 40, 40}, 40) == BaseStats {0, 40, 7});         // a weapon
static_assert(KeptBase({0, 0, 0}, {5, 24, 24}, 24) == BaseStats {5, 0, 0});       // zero maximum durability stays zero
// A row that rolls `dur`: 90 of 90 (50 and a roll of 40) with a new roll of 20 is 70 of 70, never above it nor repaired
static_assert(KeptBase({0, 50, 90}, {0, 50, 70}, 70) == BaseStats {0, 50, 70});
static_assert(KeptBase({0, 50, 60}, {0, 50, 70}, 70) == BaseStats {0, 50, 60});
static_assert(KeptBase({0, 50, 70}, {0, 50, 90}, 90) == BaseStats {0, 50, 70});
static_assert(KeptBase({103, 12, 6}, {120, 12, 12}, 0) == BaseStats {103, 12, 6});  // no maximum read: indestructible
// A recipe's bonus is kept; the row's own is not doubled
static_assert(After({-40, 0, 0}, {}) == OwnStats {-40, 0, 0});
static_assert(After({-90, 0, 0}, {-50, 0, 0}) == OwnStats {-90, 0, 0});           // row -50 and corruption -40
static_assert(Missing({-50, 1, 0}, {-50, 1, 0}) == OwnStats {});
static_assert(Missing({}, {-50, 1, 0}) == OwnStats {});
static_assert(After({0, 1, 0}, {}) == OwnStats {0, 1, 0});
static_assert(After({0, 2, 0}, {0, 1, 0}) == OwnStats {0, 1, 0});
static_assert(After({0, 0, 5}, {}) == OwnStats {0, 0, 5});                        // the skin variant, not a flag
// A second reroll changes nothing more
static_assert(After(After({-90, 1, 5}, {-50, 0, 0}), {-50, 0, 0}) == OwnStats {-90, 1, 5});
// Only the three stats count; the rest roll again
static_assert(OwnOf(91, -40) == OwnStats {-40, 0, 0} && OwnOf(152, 1) == OwnStats {0, 1, 0} && OwnOf(396, 5) == OwnStats {0, 0, 5});
static_assert(OwnOf(270, 5) == OwnStats {} && OwnOf(437, 5) == OwnStats {} && OwnOf(16, 150) == OwnStats {} && OwnOf(31, 9) == OwnStats {});

}  // namespace

int main() {
	using namespace pd2::cubeleftover;
	using pd2::reroll::Inputs;
	const Inputs press {{10, 58}, {11, 3}, 2};
	Inputs inventory {};
	inventory.Add(true, 11, 3);
	inventory.Add(false, 10, 58);
	if (!press.Matches(inventory) || press.Matches({{20, 58}, {21, 3}, 2}) ||
	    press.Matches({{10, 58}, {12, 3}, 2}) || press.Matches({{12, 58}, {11, 3}, 2}) ||
	    press.Matches({{10, 57}, {11, 3}, 2}) || press.Matches({{10, 58}, {11, 2}, 2})) {
		return 1;
	}
	inventory.Add(true, 11, 3);
	if (press.Matches(inventory) || Inputs{{10, 1}, {}, 2}.Valid() || Inputs{{10, 1}, {11, 0}, 2}.Valid()) {
		return 2;
	}
	if (OwnerOf(1, 1, false) != Owner::Local || OwnerOf(2, 1, true) != Owner::Named ||
	    OwnerOf(2, 1, false) != Owner::Unknown || JobRuns(true, true, false) || JobRuns(true, false, true)) {
		return 3;
	}
	Gate gate;
	uint32_t first, next;
	if (!gate.Begin(first) || gate.Begin(next)) return 4;
	gate.Reset();
	if (!gate.Begin(next) || gate.Live(first) || gate.Finish(first) || !gate.Live(next) || !gate.Finish(next)) return 5;
	return 0;
}
