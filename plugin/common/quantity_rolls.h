// Item Quantity (#1596): how many extra rolls of a monster's own TC a kill gets, and which treasure class its own drop
// rolled, without engine types.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pd2::quantity {

inline constexpr int32_t MaxExtraRolls = 10;  // a cap, so a huge stat cannot stall the server thread

// `percent` is the killer's Item Quantity stat; each 100 is one extra roll, the rest a percent chance of one more.
// `roll` is a random number in 0..99.
constexpr auto ExtraRolls(int32_t percent, uint32_t roll) noexcept -> int32_t {
	if (percent <= 0) {
		return 0;
	}
	const int32_t n = percent / 100 + (roll < static_cast<uint32_t>(percent % 100) ? 1 : 0);
	return n < MaxExtraRolls ? n : MaxExtraRolls;
}

static_assert(ExtraRolls(0, 0) == 0 && ExtraRolls(-30, 0) == 0);
static_assert(ExtraRolls(30, 29) == 1 && ExtraRolls(30, 30) == 0 && ExtraRolls(30, 99) == 0);
static_assert(ExtraRolls(100, 99) == 1 && ExtraRolls(130, 0) == 2 && ExtraRolls(130, 30) == 1);
static_assert(ExtraRolls(5000, 0) == MaxExtraRolls);

// The roll of a monster's own drop, from the treasure roll notice until that monster's death notice. The newest note
// of a monster wins. A full table overwrites the oldest entry, so drops with no death notice cannot grow it.
struct StockRoll {
	uint32_t monster = 0;  // unit id
	uint32_t treasureClass = 0;  // 0: an empty entry
	uint32_t itemLevel = 0;
};

class StockRolls {
public:
	constexpr void Note(const StockRoll& roll) noexcept {
		if (StockRoll* old = Find(roll.monster)) {
			*old = roll;
			return;
		}
		entries_[next_] = roll;
		next_ = (next_ + 1) % Size;
	}

	// The monster's roll, or an empty one; forgets it.
	constexpr auto Take(uint32_t monster) noexcept -> StockRoll {
		StockRoll* found = Find(monster);
		if (found == nullptr) {
			return {};
		}
		const StockRoll roll = *found;
		*found = {};
		return roll;
	}

	static constexpr size_t Size = 64;

private:
	constexpr auto Find(uint32_t monster) noexcept -> StockRoll* {
		for (StockRoll& e : entries_) {
			if (e.treasureClass != 0 && e.monster == monster) {
				return &e;
			}
		}
		return nullptr;
	}

	StockRoll entries_[Size] {};
	size_t next_ = 0;
};

static_assert([] {
	StockRolls r;
	r.Note({7, 675, 4});
	r.Note({8, 1033, 4});
	r.Note({7, 1108, 12});  // the newest wins
	const bool newest = r.Take(7).treasureClass == 1108 && r.Take(7).treasureClass == 0;
	return newest && r.Take(8).itemLevel == 4 && r.Take(9).treasureClass == 0;
}());

}  // namespace pd2::quantity
