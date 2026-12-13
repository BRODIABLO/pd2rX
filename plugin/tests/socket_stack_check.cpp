// Host checks for socket_stack.h. A socket click on a held stack is refused before anything moves (D2R's click handler
// asserts on a 0 from the insert, so the insert itself is never refused), a later game update splits the stack rest-first
// (SplitOff, keep 1), and the next click inserts one. Every path keeps the stack's units: either one is socketed and the
// other N-1 are with the owner, or nothing is socketed and all N are with the owner.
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

// What happens to the split job queued by the first click
enum class Job {
	Runs,        // the job runs and the player still holds the stack
	Discarded,   // dropped before it runs (a session reset, a new game)
	PlayerLeft,  // the job runs, but its player disconnected: no stack is found
	NoRoom,      // the job runs and the rest cannot be made (a full inventory)
	NoCut,       // the rest was made, the cursor stack could not be cut: the rest is taken back
	NoUndo,      // as NoCut, but taking the rest back fails too
};

// One owner's units: on the cursor, in the inventory, in the target's sockets
struct World {
	int32_t cursor = 0, inventory = 0, socket = 0;
	int32_t classified = 0;  // what the handler saw on the first click
};

// D2R's handler for one click: the classifier result (the hook's), then the insert only for SocketAccepted. The insert takes
// the whole cursor unit, as D2R's does.
void Click(World& w) {
	const int32_t native = w.cursor > 0 ? SocketAccepted : 1;
	w.classified = RefusesHeldStack(native, w.cursor > 0, w.cursor) ? SocketRefused : native;
	if (w.classified == SocketAccepted) {
		w.socket += w.cursor;
		w.cursor = 0;
	}
}

// The game update that runs the queued split (SplitStacks: the stack still held by that player, keep 1)
void RunJob(World& w, Job job) {
	if (job == Job::Discarded) {
		return;
	}
	const int32_t held = job == Job::PlayerLeft ? 0 : w.cursor;
	int32_t made = 0;
	SplitOff(
	    held, 1,
	    [&](int32_t rest) {
		    if (job == Job::NoRoom) {
			    return false;
		    }
		    made = rest;
		    w.inventory += rest;
		    return true;
	    },
	    [&](int32_t keep) {
		    if (job == Job::NoCut || job == Job::NoUndo) {
			    return false;
		    }
		    w.cursor = keep;
		    return true;
	    },
	    [&]() {
		    if (job != Job::NoUndo) {
			    w.inventory -= made;
		    }
	    });
}

auto Play(int32_t stack, Job job) -> World {
	World w {.cursor = stack};
	Click(w);
	RunJob(w, job);
	return w;
}

}  // namespace

int main() {
	check("an accepted click of a held stack is refused", RefusesHeldStack(SocketAccepted, true, 2));
	check("a single goes through D2R's path", !RefusesHeldStack(SocketAccepted, true, 1));
	check("a source not on the cursor is never split", !RefusesHeldStack(SocketAccepted, false, 10));
	check("a click the classifier already refused stays its own", !RefusesHeldStack(1, true, 10) && !RefusesHeldStack(4, true, 10));
	check("the refusal is one of the classifier's own results", SocketRefused != SocketAccepted && SocketRefused >= 0 && SocketRefused <= 4);

	for (const int32_t n : {2, 10}) {
		const World first = Play(n, Job::Runs);
		check(n == 2 ? "N=2: the first click inserts nothing" : "N=10: the first click inserts nothing",
		      first.classified == SocketRefused && first.socket == 0);
		check(n == 2 ? "N=2: the split leaves one on the cursor, one in the inventory"
		             : "N=10: the split leaves one on the cursor, nine in the inventory",
		      first.cursor == 1 && first.inventory == n - 1);
		World second = first;
		Click(second);
		check(n == 2 ? "N=2: the second click inserts one through D2R" : "N=10: the second click inserts one through D2R",
		      second.classified == SocketAccepted && second.socket == 1 && second.cursor == 0 && second.inventory == n - 1);

		for (const Job job : {Job::Discarded, Job::PlayerLeft, Job::NoRoom, Job::NoCut}) {
			const World w = Play(n, job);
			check(n == 2 ? "N=2: a job that cannot split leaves all of the stack on the cursor"
			             : "N=10: a job that cannot split leaves all of the stack on the cursor",
			      w.socket == 0 && w.cursor == n && w.inventory == 0);
			World retry = w;
			Click(retry);
			check(n == 2 ? "N=2: the next click is refused again, nothing inserted" : "N=10: the next click is refused again, nothing inserted",
			      retry.socket == 0 && retry.cursor == n);
		}
		const World kept = Play(n, Job::NoUndo);
		check(n == 2 ? "N=2: a failed undo keeps both stacks (never fewer units)" : "N=10: a failed undo keeps both stacks (never fewer units)",
		      kept.socket == 0 && kept.cursor == n && kept.inventory == n - 1);

		for (const Job job : {Job::Runs, Job::Discarded, Job::PlayerLeft, Job::NoRoom, Job::NoCut}) {
			World w = Play(n, job);
			Click(w);
			const bool split = w.socket == 1 && w.cursor + w.inventory == n - 1;
			const bool whole = w.socket == 0 && w.cursor + w.inventory == n;
			check(n == 2 ? "N=2: one inserted and N-1 kept, or none inserted and N kept"
			             : "N=10: one inserted and N-1 kept, or none inserted and N kept",
			      split != whole);
		}
	}

	const World single = Play(1, Job::Runs);
	check("a single is inserted on the first click, no split", single.classified == SocketAccepted && single.socket == 1 &&
	                                                                single.cursor == 0 && single.inventory == 0);

	// SplitOff, also the stash deposit's split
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
