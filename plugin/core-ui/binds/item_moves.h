// #1423. What a quick item move needs from the SDK: the clicked grid cell or Gems / Materials / Runes cell, and a TCP/IP
// guest's move requests. The decisions below are pure, so plugin/tests/item_moves_check.cpp runs them on the host.
#pragma once

#include "stash_home.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>

#include <cstdint>

namespace item_moves {

namespace items = D2RL::Items;
using Container = items::ItemContainer;
using Outcome = D2RL::Inventory::ItemMoveOutcome;

// A guest's drop is PickUp then Drop. Every other move is Single. Return puts a stranded item back in its old cell.
enum class Step : uint8_t { Single, PickUp, Drop, Return, Place };
enum class Where : uint8_t { Source, Cursor, Target, Elsewhere, Lost };
enum class Next : uint8_t { Done, Drop, Return, Stop };

constexpr bool SameCell(const items::ItemInfo& a, const items::ItemInfo& b) noexcept {
	return a.container == b.container && a.x == b.x && a.y == b.y &&
	       (a.container != Container::SharedStash || a.sharedStashPage == b.sharedStashPage);
}

// A client reads a tab's stack as Belt when it was put there in this game, and as a shared stash item of no known tab when the game
// was joined or loaded with it (seen on 1.4.2). Both have an inventory page; a potion in a belt has none.
constexpr bool InTab(const items::ItemInfo& item) noexcept {
	return item.container == Container::AdvancedStash || (item.container == Container::Belt && item.inventoryPage >= 0) ||
	       (item.container == Container::SharedStash && item.sharedStashPage == UINT32_MAX);
}

// Where the item is now. now is null when its handle no longer resolves.
constexpr Where Locate(const items::ItemInfo* now, const items::ItemInfo& from, Container target) noexcept {
	if (now == nullptr || now->runtimeId != from.runtimeId || now->code != from.code) return Where::Lost;
	if (now->container == Container::Cursor) return Where::Cursor;
	if (SameCell(*now, from)) return Where::Source;
	// the client reads a dropped item's container as Unknown, at its world position (seen on 1.4.2)
	if (target == Container::Ground) {
		return now->container == Container::Ground || now->container == Container::Unknown ? Where::Target : Where::Elsewhere;
	}
	return now->container == target ? Where::Target : Where::Elsewhere;
}

// What follows a result. Only an item seen on the cursor after a definite answer is ever moved again: TimedOut and Cancelled
// may still apply on the host, so a second command could lose or double the item. A refused Return is not tried again.
constexpr Next After(Step step, Outcome outcome, Where where) noexcept {
	if (outcome == Outcome::Applied) {
		if (step != Step::PickUp) return Next::Done;
		return where == Where::Cursor ? Next::Drop : Next::Stop;
	}
	// one named move to or from the cursor: wherever the item is after it, it stays
	if (outcome != Outcome::Refused || step == Step::Place) return Next::Stop;
	if (where == Where::Cursor) return step == Step::Return ? Next::Stop : Next::Return;
	// a drop that worked can be reported as Refused
	return where == Where::Target && step != Step::PickUp ? Next::Done : Next::Stop;
}

// How many to take out of a tab that holds count: at most limit, and never past one stack (#2899).
constexpr uint32_t TabTake(uint32_t count, uint32_t limit) noexcept {
	const uint32_t most = limit < uint32_t(pd2::affinity::WithdrawMax) ? limit : uint32_t(pd2::affinity::WithdrawMax);
	return count < most ? count : most;
}

// How many of left more items a carried stack of have takes.
constexpr int32_t TopUp(int32_t have, int32_t left) noexcept {
	const int32_t room = have > 0 && have < pd2::affinity::WithdrawMax ? pd2::affinity::WithdrawMax - have : 0;
	return left < 1 ? 0 : left < room ? left : room;
}

// How much of a stack a tab with count of capacity takes: all of it, or what still fits.
constexpr int32_t TabUnits(int32_t quantity, uint32_t count, uint32_t capacity) noexcept {
	const int32_t room = count < capacity ? static_cast<int32_t>(capacity - count) : 0;
	return room < quantity ? room : quantity;
}

// ---- UI thread unless noted ----
bool Install(const D2RL::PluginContext* context) noexcept;
// True on a joined TCP/IP client, which has no game thread.
bool Guest() noexcept;
// A guest move is open. Start and Drop refuse until its result is in.
bool Busy() noexcept;
// True while a guest move of this item is open: its stack on the cursor is ours, not the player's (#1792).
bool Moving(uint32_t runtimeId) noexcept;

using Arrived = void (*)(const items::ItemInfo& now) noexcept;
// Asks for one move to an automatic cell. arrived (optional) runs once when the item is seen at the target.
bool Start(const items::ItemInfo& item, Container target, uint32_t page = 0, Arrived arrived = nullptr) noexcept;
bool Drop(const items::ItemInfo& item) noexcept;
// Asks once for this exact move and never sends a second one. arrived runs when the host applied it (pd2rX #114).
bool Place(const items::ItemInfo& item, const items::ItemPlace& to, Arrived arrived) noexcept;
// The item would fit in the player's container now, at cell.
bool Fits(const items::ItemInfo& item, Container target, items::ItemPlace* cell = nullptr) noexcept;

// Either thread. True when the Gems, Materials or Runes tab takes this item. A cell that was never used has no entry yet.
bool TabItem(D2RL::ItemHandle item) noexcept;
// Game thread. Puts a TabItem of count units in its tab; what does not fit stays in its cell. D2R's own insert counts a stack as one
// item, so a Place of 20 El runes alone added 1 and lost 19 (game check, BRODIABLO/Diablo#1423; core-rules/stash_stacks.cpp).
items::Result Deposit(D2RL::PlayerHandle player, const items::ItemInfo& item, int32_t count) noexcept;
// Either thread. The padlock lets a non-charm in rows 5-8 be dropped (#2181). False when the type cannot be read.
bool MayDropLocked(const items::ItemInfo& item) noexcept;

// True while there is room in the per-process budget of move lines, so a click never writes to the log without end.
bool MayLog() noexcept;

}  // namespace item_moves
