// #2131. A joined client's LB + RB + A on a Maps or Bossing stack past 50 withdraws 50 to its backpack, then sends
// that one new backpack stack to the Cube over the guest Cube channel.
#pragma once
#include "stock_take.h"

namespace pad_binds::stage {
using inventory_lock::stock::Bag;
constexpr int Wait = -1, Reject = -2;

// The index in now of the one new stack of the class, with every earlier backpack item unchanged.
// Wait while nothing has arrived. Anything else (a second arrival, a merge, a removal) is not this withdrawal.
constexpr int Arrival(const Bag& before, const Bag& now, uint32_t cls) noexcept {
	for (uint32_t i = 0; i < before.n; ++i) {
		const auto* same = now.Find(before.cells[i].id);
		if (!same || !(*same == before.cells[i])) return Reject;
	}
	int found = Wait;
	for (uint32_t i = 0; i < now.n; ++i) {
		if (before.Find(now.cells[i].id)) continue;
		if (now.cells[i].cls != cls || found != Wait) return Reject;
		found = static_cast<int>(i);
	}
	return found;
}
}  // namespace pad_binds::stage
