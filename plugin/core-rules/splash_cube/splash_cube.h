// core-rules: the pd2rX splash ladder's cube upgrades (BRODIABLO/Diablo#1360): what a cube op of ours takes off the
// cube's stacks. No engine types, so a host check covers it (plugin/tests/splash_cube_check.cpp); cube_rules.cpp runs
// the op. The tier and level gate is the ladder's own (plugin/common/splash_ladder.h).
#pragma once

#include <cstdint>

namespace pd2rx::splashcube {

// cubemain `op` of the eight upgrade rows; `param` is the tier the row gives. D2R has no such op, and the rows ship
// switched off: core-rules switches them on, so without it they never run.
inline constexpr uint8_t Op = 32;

inline constexpr int MaxDebits = 32;  // more than the items any of the rows can take

struct Stack {
	uint32_t unitId;
	int32_t quantity;  // what the item counts as: 1 for an item that does not stack
};

struct Debit {
	uint32_t unitId;
	uint32_t quantity;
};

struct Debits {
	Debit item[MaxDebits] {};
	int count = 0;
	uint32_t units = 0;
};

// Adds what one recipe input takes: `need` units off the stacks it matched, in their order. A stack keeps what the
// input does not need, and one it needs nothing from is left alone. False: the stacks hold fewer than `need`, or the
// press would debit more than MaxDebits items; nothing may then be consumed.
constexpr auto Take(const Stack* matched, int count, int32_t need, Debits& out) noexcept -> bool {
	for (int i = 0; i < count && need > 0; ++i) {
		const int32_t held = matched[i].quantity > 1 ? matched[i].quantity : 1;
		const int32_t take = held < need ? held : need;
		if (out.count == MaxDebits) {
			return false;
		}
		out.item[out.count++] = {matched[i].unitId, static_cast<uint32_t>(take)};
		out.units += static_cast<uint32_t>(take);
		need -= take;
	}
	return need <= 0;
}

}  // namespace pd2rx::splashcube
