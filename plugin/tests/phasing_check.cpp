// Host self-check of plugin/common/phasing.h: PD2's phasing from Blaze and from Phasing SelfAura.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target phasing_check
#include "phasing.h"

#include <cstdio>

namespace ph = pd2::phasing;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	CHECK("blaze is state 13", ph::StateBlaze == 13);

	CHECK("a Blaze cast turns phasing on", ph::OnAfterCast(1, true, true));
	CHECK("a failed cast does not", !ph::OnAfterCast(0, true, true));
	CHECK("a unit without a path does not", !ph::OnAfterCast(1, false, true));
	CHECK("another srvdo 23 skill (Energy Shield) does not", !ph::OnAfterCast(1, true, false));

	CHECK("Blaze alone: on", ph::Wanted(true, false));
	CHECK("Spectral Plate alone: on", ph::Wanted(false, true));
	CHECK("both: on", ph::Wanted(true, true));
	CHECK("Blaze ends with Spectral Plate worn: stays on", ph::Wanted(false, true));
	CHECK("Spectral Plate off during Blaze: stays on", ph::Wanted(true, false));
	CHECK("neither: off", !ph::Wanted(false, false));

	CHECK("a watch that ran this frame is live", !ph::WatchIsStale(1, 100, 1, 100));
	CHECK("a watch that ran a second ago is live", !ph::WatchIsStale(1, 100, 1, 125));
	CHECK("a watch silent for more than a second is stale", ph::WatchIsStale(1, 100, 1, 126));
	CHECK("a watch from a later frame (an older game) is stale", ph::WatchIsStale(1, 500, 1, 10));
	CHECK("a watch from another game is stale, even at a near frame", ph::WatchIsStale(1, 100, 2, 101));

	std::map<uintptr_t, ph::Watch> watches {{1, {10, 100}}, {2, {20, 100}}, {3, {30, 100}}, {4, {40, 100}}};
	ph::PruneWatches(watches, [](uintptr_t key) -> ph::Watch {
		if (key == 1) return {};  // ended game, no future cast from this unit
		if (key == 2) return {21, 101};  // game id reused
		if (key == 3) return {30, 126};  // dropped watch
		return {40, 101};  // live watch
	});
	CHECK("lookup erases ended, reused and dropped watches, keeping a live watch", watches.size() == 1 && watches.contains(4));
	for (uintptr_t key = 5; key < 105; ++key) {
		watches[key] = {key, 1};
		ph::PruneWatches(watches, [key](uintptr_t unitKey) -> ph::Watch {
			return unitKey == key ? ph::Watch{key, 2} : ph::Watch{};
		});
	}
	CHECK("successive games do not accumulate watch entries", watches.size() == 1 && watches.contains(104));

	CHECK("watch not queued, no item: phasing goes back", !ph::AfterQueueFailure(false));
	CHECK("watch not queued, Spectral Plate worn: stays on", ph::AfterQueueFailure(true));

	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
