// The split-back of core-ui's stack-split fallback (#316), on the game thread: find the stack that left the cursor and take
// N-1 of it back. core-ui runs it for the local player; core-rules runs it for a TCP/IP guest (BRODIABLO/Diablo#1335),
// with the player getPeerPlayer gives for the sender, so an item that player does not own is never found.
#pragma once
#include "../../core-ui/stack_split.h"
#include "stack_split_guest.h"

#include "log.h"
#include "map_stack.h"
#include "pd2_engine.h"
#include "sig_hook.h"

#include <D2RLPlugin/inventory.h>

#include <cstdint>

namespace pd2::splitback {

namespace items = D2RL::Items;
using C = items::ItemContainer;

struct Services {
	const D2RL::PluginContext* context;
	const D2RL::ItemService* items;
	const D2RL::InventoryService* inventory;
	bool quiet = false;  // a guest's request on the host: no line per request unless `split-trace on`
};

// A stored stack with the held item's code, as it was when that stack was picked up
struct Stack {
	uint32_t runtimeId;
	int32_t quantity;
};
inline constexpr uint32_t MaxStacks = 64;  // shortcut: stacks past 64 of one code are not noted (no merge split onto them)

struct Stacks {
	uint32_t code;
	uint32_t count;
	Stack stack[MaxStacks];
};

inline constexpr D2RL::Inventory::ItemFilter StoredFilter {.structSize = D2RL::Inventory::ItemFilterSize, .containerMask = stack_split::StoredGrids};

// The stored stacks with one code, as the SDK lists them (game thread)
struct Listed {
	uint32_t code;
	uint32_t count;
	items::ItemInfo item[MaxStacks];
};

inline auto ListCode(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* listed = static_cast<Listed*>(user);
	if (item->code == listed->code && listed->count < MaxStacks) {
		listed->item[listed->count++] = *item;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

inline void ReadQuantity(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	*static_cast<int32_t*>(user) = d2r::Engine<int32_t (*)(d2r::Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
	    reinterpret_cast<d2r::Unit*>(native), d2r::rva::StatQuantity, 0);
}

// A stack's count; the SDK reads 0 for a shared stash stack (#1820), so that one is read off the native item (game
// thread). 0 when neither read works.
inline auto Quantity(const Services& sdk, const items::ItemInfo& item) noexcept -> int32_t {
	int32_t count = item.quantity;
	if (count == 0 && d2r::sig::UnitStat.state == sigscan::State::Ok &&
	    sdk.items->editNativeItem(sdk.context, item.handle, ReadQuantity, &count) != items::Result::Success) {
		count = 0;
	}
	return count;
}

// The player's stored stacks of one code with their counts (game thread)
inline auto Note(const Services& sdk, D2RL::PlayerHandle player, uint32_t code) noexcept -> Stacks {
	static Listed listed;
	listed = {.code = code};
	sdk.inventory->forEachInventoryItem(sdk.context, player, &StoredFilter, ListCode, &listed);
	Stacks noted {.code = code};
	for (uint32_t i = 0; i < listed.count; ++i) {
		noted.stack[noted.count++] = {listed.item[i].runtimeId, Quantity(sdk, listed.item[i])};
	}
	return noted;
}

// What the job found: the held stack itself, whole, or the noted stack it merged into
// One stack that left a cursor
struct Job {
	D2RL::PlayerHandle player;
	uint32_t code;
	uint32_t runtimeId;
	int32_t held;
};

struct Placed {
	items::ItemInfo item;
	int32_t before;
	int32_t quantity;
};

// The counts are read after the listing: the native read is a second SDK call, kept out of the iteration callback
inline auto FindPlaced(const Services& sdk, const Listed& listed, const Job& job, const Stacks& stored) noexcept -> Placed {
	for (uint32_t i = 0; i < listed.count; ++i) {
		const items::ItemInfo& item = listed.item[i];
		if (item.runtimeId == job.runtimeId) {
			return {item, 0, Quantity(sdk, item)};
		}
		for (uint32_t j = 0; j < stored.count; ++j) {
			const Stack& s = stored.stack[j];
			if (s.runtimeId == item.runtimeId && stored.code == job.code) {
				if (const int32_t now = Quantity(sdk, item); now == s.quantity + job.held) {
					return {item, s.quantity, now};
				}
			}
		}
	}
	return {};
}

inline auto Move(const Services& sdk, D2RL::PlayerHandle player, D2RL::ItemHandle item, const items::ItemDestination& to) noexcept -> items::Result {
	items::ExistingItemOperation op {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Move, .item = item};
	op.move.destination = to;
	const items::ExistingItemTransaction transaction {
		.structSize = items::ExistingItemTransactionSize, .player = player, .operationCount = 1, .operations = &op};
	items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
	return sdk.items->executeExistingItemTransaction(sdk.context, &transaction, &result);
}

inline constexpr items::ItemDestination ToInventory {
	.structSize = items::ItemDestinationSize, .container = C::Inventory, .placement = items::Placement::Automatic};

inline auto BackTo(const items::ItemInfo& at) noexcept -> items::ItemDestination {
	return {.structSize = items::ItemDestinationSize, .container = C::SharedStash, .placement = items::Placement::Exact,
	        .x = static_cast<uint32_t>(at.x), .y = static_cast<uint32_t>(at.y), .sharedStashPage = at.sharedStashPage};
}

// The piece is made with its own Area Level, so only the forced event (stat 553) is set again, and only when the split did not
// copy it (map_stack.h, RestoreMissing): read off the source before the split, set on the piece after (never both units at once)
inline void CollectForcedEvent(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	auto& saved = *static_cast<pd2::mapstack::Saved*>(user);
	pd2::mapstack::Collect(reinterpret_cast<d2r::Unit*>(native), d2r::rva::ItemStatCostRows, d2r::rva::StatQuantity,
	                       d2r::Engine<int32_t (*)(d2r::Unit*, uint32_t, pd2::mapstack::Entry*, int32_t) noexcept>(d2r::sig::UnitStatEntries), saved);
	int32_t kept = 0;
	for (int32_t i = 0; i < saved.count; ++i) {
		if (saved.entry[i].stat == d2r::rva::StatMapForceEvent) {
			saved.entry[kept++] = saved.entry[i];
		}
	}
	saved.count = kept;
}

inline void ApplyNative(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	pd2::mapstack::Apply(reinterpret_cast<d2r::Unit*>(native), *static_cast<const pd2::mapstack::Saved*>(user),
	                     [](d2r::Unit* unit, int32_t stat, int32_t value, int32_t layer) noexcept {
		                     d2r::Engine<void (*)(d2r::Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(unit, stat, value, layer);
	                     });
}

// Native: the SDK's ItemInfo has no item type; ItemIsType walks the type's parents as PD2's test does
inline void CheckRefused(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	const auto isType = d2r::Engine<int32_t (*)(d2r::Unit*, int32_t) noexcept>(d2r::sig::ItemIsType);
	*static_cast<bool*>(user) = stack_split::RefusedByType([&](int32_t type) { return isType(reinterpret_cast<d2r::Unit*>(native), type) != 0; });
}

struct Outcome {
	directsplit::BackResult result;
	bool homeFailed;  // a shared stash stack was left in the inventory
};

// Splits N-1 of the stack that left `job.player`'s cursor back to it
inline auto Split(const Services& sdk, const Job& job, const Stacks& stored) noexcept -> Outcome {
	using Result = directsplit::BackResult;
	Outcome outcome {Result::NotFound, false};
	// The UI thread's handle is to the client's unit, stale on the game thread and without seeds, so find the server's
	// unit by its code and unit id, which the two share
	static Listed stacks;
	stacks = {.code = job.code};
	const auto listed = sdk.inventory->forEachInventoryItem(sdk.context, job.player, &StoredFilter, ListCode, &stacks);
	const Placed found = FindPlaced(sdk, stacks, job, stored);
	items::ItemInfo placed = found.item;
	const uint32_t back = stack_split::SplitOff(job.code, job.held, true, found.before, found.quantity, placed.container);
	const D2RL::PlayerHandle player = job.player;
	if (listed != D2RL::Inventory::Result::Success || back == 0) {
		// Not found (dropped, merged into a stack not noted) or not split (a tome)
		return outcome;
	}
	const bool shared = placed.container == C::SharedStash;
	const items::ItemInfo home = placed;
	bool refused = true;  // stays true (no split) if the item cannot be read
	sdk.items->editNativeItem(sdk.context, placed.handle, CheckRefused, &refused);
	if (refused) {
		if (!sdk.quiet) {
			plog::Info("split: refused, code %08x is a throwable or ammo (PD2 never splits those), %d stays whole", placed.code,
			           found.quantity);
		}
		outcome.result = Result::Refused;
		return outcome;
	}
	// splitStack refuses the shared stash (#1820): the stack goes to the inventory first, the same item and handle
	if (shared) {
		const items::Result out = D2RL::HasItemServiceCapability(sdk.items, items::ItemServiceCapability::SharedStashWrite)
		                              ? Move(sdk, player, placed.handle, ToInventory)
		                              : items::Result::Unsupported;
		if (out != items::Result::Success) {
			if (!sdk.quiet) {
				plog::Info("split: refused, could not move it to the inventory (%u), %d stays whole on page %u cell %d,%d",
				           static_cast<uint32_t>(out), found.quantity, home.sharedStashPage, home.x, home.y);
			}
			outcome.result = Result::NoRoom;
			return outcome;
		}
		placed.container = C::Inventory;
	}
	// Only the forced event is set again: the piece already has its Area Level, and setting that on top doubled it on the
	// server (87 -> 174), so the piece would not stack until a reload (#1499)
	const bool isMap = pd2::mapstack::IsMapCode(placed.code);
	pd2::mapstack::Saved saved;
	if (isMap) {
		sdk.items->editNativeItem(sdk.context, placed.handle, CollectForcedEvent, &saved);
	}
	const items::SplitStackRequest request {.structSize = items::SplitStackRequestSize,
	                                        .player = player,
	                                        .sourceItem = placed.handle,
	                                        .quantity = back};
	items::SplitStackResult result {.structSize = items::SplitStackResultSize};
	const items::Result status = sdk.items->splitStack(sdk.context, &request, &result);
	outcome.result = status == items::Result::Success ? Result::Split : Result::SplitFailed;
	if (status != items::Result::Success) {
		if (!sdk.quiet) {
			plog::Warn("split: splitStack failed (%u), %d stays whole", static_cast<uint32_t>(status), found.before);
		}
	}
	if (shared) {
		// What stays down goes home: the one item, or the whole stack when the split failed
		const items::Result returned = Move(sdk, player, placed.handle, BackTo(home));
		outcome.homeFailed = returned != items::Result::Success;
		if (returned != items::Result::Success) {
			if (!sdk.quiet) {
				plog::Warn("split: shared stash page %u cell %d,%d: back home failed (%u), left in the inventory", home.sharedStashPage,
				           home.x, home.y, static_cast<uint32_t>(returned));
			}
		}
	}
	if (isMap && saved.count > 0 && status == items::Result::Success) {
		const auto read = [&](D2RL::ItemHandle item, pd2::mapstack::Saved& out) noexcept {
			return sdk.items->editNativeItem(sdk.context, item, CollectForcedEvent, &out) == items::Result::Success;
		};
		const auto restored = pd2::mapstack::RestoreMissing(
		    saved, [&](pd2::mapstack::Saved& out) noexcept { return read(result.cursorItem, out); },
		    [&](const pd2::mapstack::Saved& missing) noexcept {
			    auto some = missing;
			    return sdk.items->editNativeItem(sdk.context, result.cursorItem, ApplyNative, &some) == items::Result::Success;
		    });
		if (!sdk.quiet) {
			pd2::mapstack::Saved now;
			const bool known = read(placed.handle, now);
			if (!restored.ok) {
				plog::Warn("split: the forced event (%d entries) was not set on the new map piece", saved.count);
			}
			plog::Info("split: forced event (553): source %d -> %d, piece %d -> %d", pd2::mapstack::FirstValue(saved),
			           known ? pd2::mapstack::FirstValue(now) : -1, restored.before, restored.after);
		}
	}
	// #2097: on a shared stash page the move back home takes over the client's cursor (as a merge's move does, #1762), so
	// the client held the rest undrawn until the next click put it down. An editItem of the cursor stack to its own count,
	// after that move, sends it again (0x9d action 0x15: the client rebuilds it as its cursor item), as stash_affinity's
	// ResendCursor does. An inventory, cube or personal stash split is drawn already.
	auto resent = items::Result::Unsupported;
	if (shared && status == items::Result::Success) {
		const items::ItemEdit same {.structSize = items::ItemEditSize,
		                            .fields = items::EditFieldBit(items::EditField::Quantity),
		                            .quantity = back};
		resent = sdk.items->editItem(sdk.context, player, result.cursorItem, &same);
	}
	if (shared && status == items::Result::Success && resent != items::Result::Success) {
		if (!sdk.quiet) {
			plog::Warn("split: the cursor stack could not be sent again (%u)", static_cast<uint32_t>(resent));
		}
	}
	return outcome;
}

}  // namespace pd2::splitback
