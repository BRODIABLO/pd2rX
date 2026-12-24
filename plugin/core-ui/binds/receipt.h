#pragma once

#include "transfer.h"
#include "guest_stash.h"

namespace hotkeys::binds {

// ItemInfo has no dimensions and a one-unit stack also reports quantity one.
// The build reads every base, including ineligible items that still occupy space.
struct Base {
	int width, height;
	bool ordinary, stack;
};
constexpr Base Lookup(uint32_t code) noexcept {
	switch (code) {
#include "guest_item_grid.inc"
	default: return {};
	}
}

struct Grid {
	int offset, width, height;

	constexpr bool Contains(int x, int y, Base base) const noexcept {
		return base.width > 0 && base.height > 0 && x >= 0 && y >= 0 &&
		       x <= width - base.width && y <= height - base.height;
	}
	constexpr int End() const noexcept { return offset + width * height; }
	constexpr int Index(int x, int y) const noexcept { return offset + y * width + x; }
};
constexpr Grid Stash {0, 10, 10}, Pack {Stash.End(), 10, 8}, Cube {Pack.End(), 4, 4};

// Only use the host's freshly resolved item. A tall item can straddle the padlock.
constexpr int BottomRow(const items::ItemInfo& item) noexcept {
	const auto grid = item.container == C::Inventory ? Pack : Cube;
	const auto base = Lookup(item.code);
	return grid.Contains(item.x, item.y, base) ? item.y + base.height - 1 : -1;
}

// A guest's stash item that may go straight to the Cube. A request moves a stack whole only.
constexpr bool CanStage(const items::ItemInfo& item) noexcept {
	const auto base = Lookup(item.code);
	return (item.container == C::PersonalStash ||
	        (item.container == C::SharedStash && item.sharedStashPage < pd2::affinity::FirstReservedPage)) &&
	       item.runtimeId && (base.stack ? item.quantity >= 1 && item.quantity <= pd2::affinity::WithdrawMax : item.quantity == 1) &&
	       item.code != Box && base.ordinary &&
	       Stash.Contains(item.x, item.y, base) && guest_stash::Ordinary(item.container, item.code, 0);
}

}  // namespace hotkeys::binds
