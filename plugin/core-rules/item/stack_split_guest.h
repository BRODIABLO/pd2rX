#pragma once
#include "stack_split_transaction.h"
#include "stash_home.h"
#include <D2RLPlugin/item.h>

namespace pd2::directsplit {
// Channel compatibility covers the entire layout. Quantities are stale-click
// guards only. No player, handle, stack limit or transfer amount crosses the wire.
inline constexpr uint64_t SplitV1 = 0x5044325233363301ull;
struct Intent {
	uint64_t session, serial;
	Request seen;
	D2RL::Items::ItemContainer grid;
	uint32_t page, x, y;
	int32_t targetCount;
	uint32_t reserved;
	bool operator==(const Intent&) const = default;

	bool Valid() const noexcept {
		using Grid = D2RL::Items::ItemContainer;
		if (!session || !serial || reserved || !seen.id || !seen.code || seen.id == seen.target ||
		    seen.quantity < 2 || seen.quantity > 511 ||
		    (seen.target ? targetCount < 1 || targetCount >= 511 : targetCount != 0)) return false;
		// inventory.txt. The SDK enforces the player's actual grid, occupancy
		// and writable pages again at exact placement.
		switch (grid) {
		case Grid::Inventory: return !page && x < 10 && y < 8;
		case Grid::Cube: return !page && x < 4 && y < 4;
		case Grid::PersonalStash: return !page && x < 10 && y < 10;
		case Grid::SharedStash: return !seen.target && page < affinity::FirstReservedPage && x < 10 && y < 10;
		default: return false;
		}
	}
};
static_assert(sizeof(Intent) == 56);

// The split-back of core-ui's fallback (BRODIABLO/Diablo#1335). Note: a stack was picked up, so the host notes the
// sender's stacks of that code before a put-down can merge it. Split: it left the cursor with Ctrl (or the pad's
// modifier) held. Only the held stack's code, unit id and count cross the wire: no player, grid or amount.
enum class BackOp : uint32_t { Note = 1, Split = 2 };
enum class BackResult : uint32_t { Split, Noted, Rejected, NotFound, Refused, NoRoom, SplitFailed, Unavailable };
struct Back {
	uint64_t session, serial;
	BackOp op;
	uint32_t code, runtimeId;
	int32_t held;

	bool Valid() const noexcept {
		return session && serial && (op == BackOp::Note || op == BackOp::Split) && code && runtimeId && held >= 2 && held <= 511;
	}
};
static_assert(sizeof(Back) == 32);
struct BackReply {
	uint64_t serial;
	BackResult result;
	uint32_t reserved;
};
static_assert(sizeof(BackReply) == 16);

// core-rules' export that core-ui sends through: the channel is core-rules', and SDK handles do not cross plugins
inline constexpr char SendBackExport[] = "Pd2rXSendSplitBack";
using SendBackFn = bool (*)(uint32_t op, uint32_t code, uint32_t runtimeId, int32_t held) noexcept;

inline const char* Why(BackResult result) noexcept {
	switch (result) {
	case BackResult::Split: return "split";
	case BackResult::Noted: return "noted";
	case BackResult::Rejected: return "the host rejected the request (stale or malformed)";
	case BackResult::NotFound: return "the host found no such whole stack among your stored items";
	case BackResult::Refused: return "throwables and ammo never split";
	case BackResult::NoRoom: return "no inventory room to split a shared stash stack";
	case BackResult::SplitFailed: return "the host could not split the stack";
	default: return "the host cannot split stacks";
	}
}

// One high-water mark and one cached outcome per connected peer. An exact
// duplicate returns that outcome even if the player has since refilled the stack.
struct Session {
	uint64_t peer, token, player;
	Intent last;
	Result outcome;
	bool stopped;
	uint64_t backSerial;

	// The sender's player for one split-back request, or zero: its own peer and token, a new serial, a resolved player
	template<class Resolve>
	uint64_t Admit(uint64_t sender, const Back& back, Resolve resolve) noexcept {
		if (!sender || peer != sender || token != back.session || !back.Valid() || stopped || back.serial <= backSerial) return 0;
		const auto current = resolve(sender);
		if (!current || (player && current != player)) return 0;
		player = current;
		backSerial = back.serial;
		return current;
	}

	template<class Resolve, class Transfer>
	Result Receive(uint64_t sender, const Intent& intent, Resolve resolve, Transfer transfer) noexcept {
		if (!sender || peer != sender || token != intent.session || !intent.Valid()) return Result::Rejected;
		const auto current = resolve(sender);
		if (!current || (player && current != player)) return Result::Rejected;
		player = current;
		if (last == intent) return outcome;
		if (stopped || intent.serial <= last.serial) return Result::Rejected;
		last = intent;
		outcome = transfer(current, intent);
		stopped = outcome == Result::IntegrityFailure || outcome == Result::RefreshFailed;
		return outcome;
	}
};

template<class Send>
bool SendIfSupported(bool connected, const Intent& intent, Send send) noexcept {
	if (!connected || !intent.Valid()) return false;
	send(intent);
	return true; // even an ambiguous transport error must consume the grid click
}
}  // namespace pd2::directsplit
