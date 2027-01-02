// A stack split in two around a native move that would take it whole (#2119, #2616, #3239), using the SDK types so
// tests/socket_stack_check.cpp builds it on the host.
//
// A stash tab takes only what fits, and a stash deposit that stops short loses its detached source, so the stash hook
// refuses before anything is consumed and a later game update splits the stack (SplitOff): one exchange makes the rest in the
// inventory and cuts the source to what the next click may move.
//
// The socket insert cannot refuse: D2R's socket click handler asserts on a 0 from the insert (BC_ASSERT(added),
// PlrMsg.cpp:5589, right after the call), and the D2RLoader ends the game on that assert (BRODIABLO/Diablo#959). So a held
// stack sockets one in one click (SocketOne): its quantity is written to 1, D2R's own insert runs and its result is
// returned unchanged, and a later game update makes the other N-1 (PlaceRest).
#pragma once

#include <D2RLPlugin/item.h>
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

// The filler units already split in this game (see SocketOne): a ring of game and unit ids, the oldest dropped when full. Not
// thread-safe: the caller holds its lock.
template <int Capacity>
class SplitFillers {
public:
	void Remember(uint64_t id) noexcept {
		if (Has(id)) {
			return;
		}
		slots_[next_] = {id, true};
		next_ = (next_ + 1) % Capacity;
	}
	auto Has(uint64_t id) const noexcept -> bool {
		for (const Slot& slot : slots_) {
			if (slot.used && slot.id == id) {
				return true;
			}
		}
		return false;
	}
	void Forget(uint64_t id) noexcept {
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
		uint64_t id;
		bool used;
	};
	Slot slots_[Capacity] {};
	int next_ = 0;
};

// PluginSDK item.h, TransactionInput and Transaction (#3262): a partial debit updates the source in place. The loader
// commits the entire exchange or rolls back staged outputs and leaves inputs unchanged. Never fall back to separate
// create/edit/destroy calls: if both edit and destroy fail, the player can keep the remainder on every retry.
template <typename Exchange>
auto SplitOff(D2RL::PlayerHandle player, const D2RL::Items::ItemInfo& source, int32_t keep, Exchange exchange) noexcept -> D2RL::Items::Result {
	namespace items = D2RL::Items;
	if (keep < 1 || source.quantity <= keep) {
		return items::Result::InvalidArgument;
	}
	const auto left = static_cast<uint32_t>(source.quantity - keep);
	const items::TransactionInput input {.item = source.handle, .quantity = left, .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty};
	const items::ItemCreateSpec spec {.structSize = items::ItemCreateSpecSize,
	                                  .code = source.code,
	                                  .quality = items::Quality::Normal,
	                                  .qualityRecordId = items::RandomQualityRecord,
	                                  .itemLevel = source.itemLevel > 0 ? source.itemLevel : 1,
	                                  .seedMode = items::SeedMode::Random,
	                                  .quantity = left,
	                                  .durability = items::DefaultValue,
	                                  .stateFlags = items::ItemStateIdentified,
	                                  .destination = {.structSize = items::ItemDestinationSize,
	                                                  .container = items::ItemContainer::Inventory,
	                                                  .placement = items::Placement::Automatic}};
	D2RL::ItemHandle rest = D2RL::InvalidItemHandle;
	const items::Transaction transaction {.structSize = items::TransactionSize, .player = player, .inputCount = 1, .outputCount = 1,
	                                      .inputs = &input, .outputs = &spec, .outputItems = &rest, .outputCapacity = 1};
	return exchange(transaction);
}

// After a refused click the client still has a pending cursor item. The exchange debits it on the server but
// does not clear that pending state (#3262). As in core-ui's ResendCursor, edit the item to its own count to
// publish it again. This is after commit: a failed refresh must never undo or repeat the exchange.
template <typename Service>
auto RefreshCursor(const D2RL::PluginContext* context, const Service& service, D2RL::PlayerHandle player,
                   const D2RL::Items::ItemInfo& source, int32_t keep) noexcept -> D2RL::Items::Result {
	namespace items = D2RL::Items;
	items::ItemInfo current {.structSize = items::ItemInfoSize};
	const auto status = service.getItemInfo(context, source.handle, &current);
	if (status != items::Result::Success) {
		return status;
	}
	if (current.runtimeId != source.runtimeId || current.container != items::ItemContainer::Cursor || current.quantity != keep) {
		return items::Result::Conflict;
	}
	const items::ItemEdit same {.structSize = items::ItemEditSize,
	                            .fields = items::EditFieldBit(items::EditField::Quantity),
	                            .quantity = static_cast<uint32_t>(current.quantity)};
	return service.editItem(context, player, source.handle, &same);
}

}  // namespace pd2::socketstack
