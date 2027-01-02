// core-rules, core-ui: pd2rX, which bonus a rare made by a Worldstone Shard gets (BRODIABLO/Diablo#2086), PD2's ProjectDiablo.dll 0x10364a40
// (docs/pd2/shard-rare-bonus.md). No engine types, so plugin/tests/rare_bonus_check.cpp covers it.
//
// The caller offers the corruption rows that match the new rare, in file order. Each "destroyed (rare)" row rolls from its
// value to 999; the first row after it with a value above the roll is the bonus. Unlike the Cube (roll <= value) the test
// is strict, so a row that follows value 250 and holds 370 takes 250-369: 120 of the 750 rolls.
#pragma once

#include <cstdint>

namespace pd2rx::rarebonus {

inline constexpr int RollTop = 1000;  // never rolled itself

class Walk {
public:
	// Offers the next row; true when its mods are the bonus. `random()` gives a number from 0 up.
	template <class Random>
	auto Take(int value, bool makesRare, Random random) noexcept -> bool {
		if (value <= 0) {
			return false;  // a roll row
		}
		if (makesRare && value < RollTop) {
			rolled_ = true;
			roll_ = value + static_cast<int>(random()) % (RollTop - value);
		}
		return rolled_ && roll_ < value;
	}

private:
	bool rolled_ = false;
	int roll_ = 0;
};

}  // namespace pd2rx::rarebonus
