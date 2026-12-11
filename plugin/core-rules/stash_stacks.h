// PD2's stacks in the RotW stash tabs (Gems, Materials, Runes; #1537): a deposited stack counts as its quantity
// (stash_stacks.cpp).
#pragma once

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

namespace d2r {
struct Unit;
}

// Swaps the tab count and add thunk slots; `report` gets one entry. True when both are in.
auto InstallStashStacks(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool;
auto StashStackCounters(char* out, size_t size) noexcept -> void;

// What DepositToTab did with the stack
enum class TabDeposit : uint8_t {
	Deposited,   // the stack is in its tab cell
	NotReady,    // the stack relays are not in: nothing was tried
	NoTab,       // the player has no RotW stash owner
	NoItem,      // no such item
	DoesNotFit,  // the cell cannot take the whole stack: nothing was tried
	Stayed,      // D2R's deposit refused it (not a tab item, for one): the stack is where it was
};
auto TabDepositText(TabDeposit result) noexcept -> const char*;
// Server, game thread: puts `player`'s inventory stack `itemId` into its RotW stash tab through D2R's own deposit, the
// server half of Ctrl+click (#852), only when the cell takes the whole stack. Anything else leaves the stack in place.
auto DepositToTab(void* game, d2r::Unit* player, uint32_t itemId) noexcept -> TabDeposit;
