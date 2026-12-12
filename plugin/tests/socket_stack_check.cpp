// Host checks for socket_stack.h. A held stack sockets one in one click and its insert never returns 0 on the hook's own
// decision (BRODIABLO/Diablo#959: D2R's click handler asserts on a 0); the rest is made a game update later. SplitOff
// (the stash deposit's split, #2616) never loses units.
#include "socket_stack.h"

#include <cstdio>
#include <initializer_list>

using namespace pd2::socketstack;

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

	// SplitOff, the stash deposit's split
	int calls = 0;
	check("no split of a single or a stack no longer held",
	      SplitOff(1, 1, [&](int32_t) { return ++calls > 0; }, [&](int32_t) { return ++calls > 0; }, [&]() { ++calls; }) ==
	              Outcome::NoRest &&
	          SplitOff(0, 1, [&](int32_t) { return ++calls > 0; }, [&](int32_t) { return ++calls > 0; }, [&]() { ++calls; }) ==
	              Outcome::NoRest &&
	          calls == 0);
	int32_t source = 9, rest = 0;
	const auto made = [&](int32_t left) {
		rest = left;
		return true;
	};
	const auto cut = [&](int32_t keep) {
		source = keep;
		return true;
	};
	check("keep 4 of 9: four stay on the source, five in the rest",
	      SplitOff(9, 4, made, cut, [&]() { rest = 0; }) == Outcome::Split && source == 4 && rest == 5);
	source = 9;
	rest = 0;
	check("a failed cut takes the rest back",
	      SplitOff(9, 4, made, [&](int32_t) { return false; }, [&]() { rest = 0; }) == Outcome::NoCut && source == 9 && rest == 0);
	check("a full inventory leaves the source whole",
	      SplitOff(9, 4, [&](int32_t) { return false; }, cut, [&]() {}) == Outcome::NoRest && source == 9);
	check("nothing to split when the source already fits",
	      SplitOff(4, 4, [&](int32_t) { return ++calls > 0; }, [&](int32_t) { return ++calls > 0; }, [&]() { ++calls; }) ==
	              Outcome::NoRest &&
	          calls == 0);
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
