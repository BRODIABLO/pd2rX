// Host checks for socket_stack.h. A held stack sockets one in one click and its insert never returns 0 on the hook's own
// decision (BRODIABLO/Diablo#959: D2R's click handler asserts on a 0); the rest is made a game update later. SplitOff
// (the stash deposit's split, #2616) is one atomic exchange (#3262): it never loses units, and a failed one mints none.
#include "socket_stack.h"

#include <cstdio>
#include <initializer_list>

using namespace pd2::socketstack;
namespace items = D2RL::Items;

namespace {

int fail = 0;

void check(const char* name, bool ok) {
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
	fail += ok ? 0 : 1;
}

// One socket click as D2R runs it: the cursor filler's quantity, D2R's insert (refuse: it returns 0 and attaches
// nothing), the job slot and the already-split fillers.
struct Click {
	int32_t quantity = 10;
	bool onCursor = true;
	bool prepared = true;  // a rest job can be scheduled for this player
	bool split = false;    // the filler was split by an earlier insert call (runeword preview replay)
	bool refuse = false;   // D2R's insert refuses
};

struct World {
	int32_t cursor = 0, socket = 0, queued = 0;
	bool remembered = false;
	Decision decision {};
};

struct Ports {
	const Click& click;
	World& w;
	int32_t quantity;
	auto AlreadySplit() -> bool { return click.split; }
	auto Prepare() -> bool { return click.prepared; }
	void Remember() { w.remembered = true; }
	void Forget() { w.remembered = false; }
	void SetQuantity(int32_t q) { quantity = q; }
	auto Insert() -> int32_t {
		if (click.refuse) {
			return 0;
		}
		w.socket = quantity;  // the whole filler unit goes in
		quantity = 0;
		return 1;
	}
	void Queue(int32_t rest) { w.queued += rest; }
};

auto Run(const Click& click) -> World {
	World w;
	Ports ports {click, w, click.quantity};
	w.decision = SocketOne(click.quantity, click.onCursor, ports);
	w.cursor = ports.quantity;
	return w;
}

// The server already committed the split. A client waiting for the refused click needs the same cursor item again.
struct CursorService {
	items::ItemInfo current;
	items::Result reply = items::Result::Success;
	mutable int sends = 0;

	auto getItemInfo(const D2RL::PluginContext*, D2RL::ItemHandle handle, items::ItemInfo* info) const -> items::Result {
		*info = current;
		return handle == current.handle ? items::Result::Success : items::Result::StaleHandle;
	}

	auto editItem(const D2RL::PluginContext*, D2RL::PlayerHandle player, D2RL::ItemHandle handle,
	              const items::ItemEdit* edit) const -> items::Result {
		++sends;
		check("refresh only republishes the owner's current cursor count",
		      player == 7 && handle == current.handle && edit->fields == items::EditFieldBit(items::EditField::Quantity) &&
		          edit->quantity == static_cast<uint32_t>(current.quantity));
		return reply;
	}
};

void CheckRefresh(int32_t quantity, int32_t keep) {
	const items::ItemInfo source {.structSize = items::ItemInfoSize, .handle = 42, .runtimeId = 13,
	                              .container = items::ItemContainer::Cursor, .quantity = quantity};
	CursorService service {source};
	const auto refresh = [&]() { return RefreshCursor(nullptr, service, 7, source, keep); };
	check("never write through a stale pre-split count", refresh() == items::Result::Conflict && service.sends == 0);
	service.current.quantity = keep;
	check("send the committed cursor stack once", refresh() == items::Result::Success && service.sends == 1);
	service.reply = items::Result::Busy;
	check("a rejected refresh has no fallback edit", refresh() == items::Result::Busy && service.sends == 2);
	service.current.container = items::ItemContainer::Inventory;
	check("never refresh a stored item", refresh() == items::Result::Conflict && service.sends == 2);
	service.current.container = items::ItemContainer::Cursor;
	++service.current.runtimeId;
	check("never refresh a replacement item", refresh() == items::Result::Conflict && service.sends == 2);
}

// The stash deposit's split (SplitStacks, keep `keep`): one exchange that debits the source in place and makes the rest in the
// inventory. A failed exchange changes nothing, so a retry can never mint a second rest (#3262).
void CheckSplit(int32_t quantity, int32_t keep, items::Result reply) {
	int32_t source = quantity, inventory = 0;
	const items::ItemInfo info {.structSize = items::ItemInfoSize, .handle = 42, .code = items::MakeItemCode("r01"), .quantity = quantity};
	const auto status = SplitOff(7, info, keep, [&](const items::Transaction& tx) {
		check("one exchange for the requesting player and source",
		      tx.player == 7 && tx.inputCount == 1 && tx.inputs->item == 42 && tx.outputCount == 1 && tx.outputCapacity == 1 &&
		          tx.outputItems && *tx.outputItems == D2RL::InvalidItemHandle);
		check("the inventory output matches the partial debit",
		      tx.outputs->destination.container == items::ItemContainer::Inventory && tx.outputs->code == info.code &&
		          tx.outputs->quantity == tx.inputs->quantity && tx.inputs->quantity == static_cast<uint32_t>(quantity - keep));
		if (reply == items::Result::Success) {
			source -= static_cast<int32_t>(tx.inputs->quantity);
			inventory += static_cast<int32_t>(tx.outputs->quantity);
		}
		return reply;
	});
	check("the exchange's result is the caller's", status == reply);
	check(reply == items::Result::Success ? "a committed split keeps every unit" : "a failed split changes nothing",
	      reply == items::Result::Success ? source == keep && inventory == quantity - keep : source == quantity && inventory == 0);
}

}  // namespace

int main() {
	check("a single goes straight in", !SocketsOne(1, true) && !SocketsOne(0, true));
	check("a stack on the cursor sockets one", SocketsOne(10, true));
	check("a socketed child loaded from a save is never split", !SocketsOne(10, false));

	const World one = Run({});
	check("a held stack of 10: one in the socket, nine queued, nothing on the cursor",
	      one.decision.path == Path::Split && one.socket == 1 && one.queued == 9 && one.cursor == 0 && one.decision.rest == 9);
	check("the insert's result is returned unchanged", one.decision.result == 1);
	check("the split filler is remembered", one.remembered);

	const World two = Run({.quantity = 2});
	check("a stack of two queues a single rest", two.socket == 1 && two.queued == 1);

	const World again = Run({.split = true});
	check("a replayed insert of a split filler sockets one and queues nothing",
	      again.decision.path == Path::Again && again.socket == 1 && again.queued == 0);

	const World whole = Run({.prepared = false});
	check("no job: D2R's insert runs unchanged with the whole stack", whole.decision.path == Path::Whole && whole.socket == 10 &&
	                                                                        whole.queued == 0 && whole.decision.result == 1);

	const World refused = Run({.refuse = true});
	check("D2R's own refusal puts the quantity back and queues nothing",
	      refused.decision.path == Path::Restored && refused.cursor == 10 && refused.queued == 0 && !refused.remembered);

	const World single = Run({.quantity = 1});
	check("a single takes D2R's insert", single.decision.path == Path::Native && single.socket == 1);

	for (const World& w : {one, two, again, whole, refused, single}) {
		check("the hook returns 0 only when D2R's insert did", (w.decision.result == 0) == (w.decision.path == Path::Restored));
	}
	struct Kept {
		const World& w;
		int32_t stack;
	};
	for (const Kept& k : {Kept {one, 10}, Kept {two, 2}, Kept {whole, 10}, Kept {refused, 10}}) {
		check("cursor + socket + queued rest equal the stack", k.w.cursor + k.w.socket + k.w.queued == k.stack);
	}

	// Where the rest goes: its stash tab through the inventory, else the inventory, else the empty cursor, else the ground
	const auto placing = [](bool inventory, bool cursorEmpty, bool cursor, bool ground, bool tab = false) {
		int tabTries = 0;
		const Place place = PlaceRestInTab(
		    cursorEmpty, [&](Place at) { return at == Place::Inventory ? inventory : at == Place::Cursor ? cursor : ground; },
		    [&]() {
			    ++tabTries;
			    return tab;
		    });
		return tabTries <= (inventory ? 1 : 0) ? place : Place::Nowhere;  // the tab is tried once, and only for an inventory rest
	};
	check("the rest goes to its stash tab", placing(true, true, true, true, true) == Place::StashTab);
	check("a full tab keeps the rest in the inventory", placing(true, true, true, true) == Place::Inventory);
	check("a full inventory never tries the tab", placing(false, true, true, true, true) == Place::Cursor);
	check("a full inventory puts the rest on the empty cursor", placing(false, true, true, true) == Place::Cursor);
	check("a full inventory and a held cursor put the rest on the ground", placing(false, false, true, true) == Place::Ground);
	check("nowhere when every place refuses", placing(false, true, false, false) == Place::Nowhere);

	SplitFillers<2> fillers;
	fillers.Remember(7);
	fillers.Remember(8);
	fillers.Remember(9);
	check("split fillers drop the oldest when full", !fillers.Has(7) && fillers.Has(8) && fillers.Has(9));
	fillers.Forget(8);
	fillers.Clear();
	check("split fillers forget and clear", !fillers.Has(8) && !fillers.Has(9));

	// SplitOff, the stash deposit's split, and the cursor refresh after it (#3262)
	CheckSplit(9, 4, items::Result::Success);
	CheckSplit(9, 4, items::Result::Conflict);        // a full inventory
	CheckSplit(10, 1, items::Result::PolicyRejected);  // rejected before commit
	CheckRefresh(10, 4);
	for (const int32_t n : {2, 10}) {
		CheckRefresh(n, 1);
	}
	int calls = 0;
	for (const int32_t keep : {-1, 0, 4, 5}) {
		const items::ItemInfo source {.structSize = items::ItemInfoSize, .quantity = 4};
		check("invalid or unnecessary splits never call the SDK",
		      SplitOff(7, source, keep, [&](const items::Transaction&) {
			      ++calls;
			      return items::Result::Success;
		      }) == items::Result::InvalidArgument && calls == 0);
	}
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
