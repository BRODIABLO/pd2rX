// A stack split in two around a native move that would take it whole (#2119, #2616), with no engine types so
// tests/socket_stack_check.cpp builds it on the host.
//
// A stash tab takes only what fits, and a stash deposit that stops short loses its detached source, so the stash hook
// refuses before anything is consumed and a later game update splits the stack (SplitOff): the rest is made in the
// inventory first, then the source is cut to what the next click may move.
//
// The socket insert cannot refuse: D2R's socket click handler asserts on a 0 from the insert (BC_ASSERT(added),
// PlrMsg.cpp:5589, right after the call), and the D2RLoader ends the game on that assert (BRODIABLO/Diablo#959). So a held
// stack sockets one in one click (SocketOne): its quantity is written to 1, D2R's own insert runs and its result is
// returned unchanged, and a later game update makes the other N-1 (PlaceRest).
#pragma once

#include <cstdint>

namespace pd2::socketstack {

// Whether the insert hook sockets one from this filler: a stack held on the cursor. The save loaders call the insert for
// socketed children too; those are never on the cursor.
constexpr auto SocketsOne(int32_t quantity, bool onCursor) noexcept -> bool {
	return onCursor && quantity > 1;
}

enum class Path : uint8_t {
	Native,    // not a held stack: D2R's insert, unchanged
	Whole,     // no rest job could be prepared: D2R's insert, unchanged (the whole stack goes in, as before #2119)
	Split,     // quantity 1 written, one unit socketed, the rest queued
	Restored,  // the insert still refused: the quantity was written back, nothing queued
	Again,     // the filler was already split by an earlier insert call: quantity 1 written, the insert, no second rest
};

struct Decision {
	int32_t result;  // D2R's insert result, always returned unchanged
	Path path;
	int32_t rest;    // units queued for the rest (Split only)
};

// The insert hook's order. The hook never returns 0 on its own decision; it returns what D2R's insert returned.
// Ports: AlreadySplit() -> bool (the filler unit was split by an earlier insert call), Prepare() -> bool (a later game
// update will run the rest job and the queue has room), Remember(), Forget(), SetQuantity(int32_t) (writes the stat and
// tells the client), Insert() -> int32_t (D2R's insert), Queue(int32_t rest).
template <typename Ports>
auto SocketOne(int32_t quantity, bool onCursor, Ports& ports) noexcept -> Decision {
	if (!SocketsOne(quantity, onCursor)) {
		return {ports.Insert(), Path::Native, 0};
	}
	// When a socketed rune completes a runeword, D2R's click handler takes its preview branch: it puts the filler back on
	// the cursor and replays the click, which inserts the same filler unit again and reads its first quantity. Its rest is
	// already queued, so this insert writes 1 and queues nothing (My Reimagined #495, run 20261204-495-stacks-head-3).
	if (ports.AlreadySplit()) {
		ports.SetQuantity(1);
		return {ports.Insert(), Path::Again, 0};
	}
	if (!ports.Prepare()) {
		return {ports.Insert(), Path::Whole, 0};
	}
	ports.Remember();
	ports.SetQuantity(1);
	const int32_t result = ports.Insert();
	if (result == 0) {  // not expected once the handler's checks passed; nothing was attached, so the stack is put back
		ports.SetQuantity(quantity);
		ports.Forget();
		return {result, Path::Restored, 0};
	}
	ports.Queue(quantity - 1);
	return {result, Path::Split, quantity - 1};
}

// Where the rest goes: the inventory, else the cursor when it is empty, else the ground. PlaceRestInTab adds the stash tab.
enum class Place : uint8_t { Inventory, Cursor, Ground, Nowhere, StashTab };

template <typename Create>
auto PlaceRest(bool cursorEmpty, Create create) noexcept -> Place {
	if (create(Place::Inventory)) {
		return Place::Inventory;
	}
	if (cursorEmpty && create(Place::Cursor)) {
		return Place::Cursor;
	}
	if (create(Place::Ground)) {
		return Place::Ground;
	}
	return Place::Nowhere;
}

// pd2rX (#852): the rest goes to its advanced (RotW) stash tab. It is made in the inventory first, as above, and `toTab`
// moves that inventory item to the tab when the tab takes it whole; a full tab leaves it in the inventory. A rest made on
// the cursor or the ground never tries the tab.
template <typename Create, typename ToTab>
auto PlaceRestInTab(bool cursorEmpty, Create create, ToTab toTab) noexcept -> Place {
	const Place place = PlaceRest(cursorEmpty, create);
	return place == Place::Inventory && toTab() ? Place::StashTab : place;
}

constexpr auto PlaceName(Place place) noexcept -> const char* {
	switch (place) {
	case Place::Inventory: return "the inventory";
	case Place::Cursor: return "the cursor";
	case Place::Ground: return "the ground";
	case Place::Nowhere: return "nowhere";
	case Place::StashTab: return "its stash tab";
	}
	return "?";
}

// The filler units already split in this game (see SocketOne): a ring of unit ids, the oldest dropped when full. Not
// thread-safe: the caller holds its lock.
template <int Capacity>
class SplitFillers {
public:
	void Remember(uint32_t id) noexcept {
		if (Has(id)) {
			return;
		}
		slots_[next_] = {id, true};
		next_ = (next_ + 1) % Capacity;
	}
	auto Has(uint32_t id) const noexcept -> bool {
		for (const Slot& slot : slots_) {
			if (slot.used && slot.id == id) {
				return true;
			}
		}
		return false;
	}
	void Forget(uint32_t id) noexcept {
		for (Slot& slot : slots_) {
			if (slot.used && slot.id == id) {
				slot = {};
			}
		}
	}
	void Clear() noexcept {
		for (Slot& slot : slots_) {
			slot = {};
		}
		next_ = 0;
	}

private:
	struct Slot {
		uint32_t id;
		bool used;
	};
	Slot slots_[Capacity] {};
	int next_ = 0;
};

enum class Outcome : uint8_t {
	Split,   // `keep` left on the source, the rest a new stack in the inventory
	NoRest,  // the rest could not be made (a full inventory, nothing to split): nothing changed
	NoCut,   // the source could not be cut to `keep`: the rest was taken back
};

// Each failure undoes the step before it, so the source and the rest always add up to `quantity`. An undo that fails keeps
// both (never fewer units).
template <typename MakeRest, typename Cut, typename DropRest>
auto SplitOff(int32_t quantity, int32_t keep, MakeRest makeRest, Cut cut, DropRest dropRest) noexcept -> Outcome {
	if (keep < 1 || quantity <= keep || !makeRest(quantity - keep)) {
		return Outcome::NoRest;
	}
	if (!cut(keep)) {
		dropRest();
		return Outcome::NoCut;
	}
	return Outcome::Split;
}

}  // namespace pd2::socketstack
