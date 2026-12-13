// Host self-check of plugin/common/hotkey_gate.h (#2619): a stash bind on either button needs the stash panel open.
#include "hotkey_gate.h"

#include <cstdio>

using namespace pd2::hotkey_gate;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	constexpr int Stash = static_cast<int>(Act::Stash), Cube = static_cast<int>(Act::Cube), Identify = static_cast<int>(Act::Identify);
	// a stash bind rebound to a left chord (stash = "alt+left")
	CHECK("left stash bind, stash shut: D2R keeps the click", LeftAct(Stash, false, true, true, false, false).act == -1);
	CHECK("left stash bind, stash open: the stash move runs", LeftAct(Stash, false, true, true, true, false).act == Stash);
	// the right-click path's rule
	CHECK("right stash bind, stash shut: no stash move", !Runs(Act::Stash, false));
	CHECK("right stash bind, stash open: the stash move runs", Runs(Act::Stash, true));
	CHECK("cube and identify run with the stash shut", Runs(Act::Cube, false) && Runs(Act::Identify, false) &&
	                                                   LeftAct(Cube, false, true, true, false, false).act == Cube &&
	                                                   LeftAct(Identify, false, true, true, false, false).act == Identify);
	// #2115: the Ctrl + click affinity route
	CHECK("ctrl + click with the stash up is the quick stash move", [] {
		const Left l = LeftAct(-1, true, true, true, true, false);
		return l.act == static_cast<int>(Act::Stash) && l.quick;
	}());
	CHECK("ctrl + click with the stash shut stays D2R's", LeftAct(-1, true, true, true, false, false).act == -1);
	CHECK("ctrl + click with the Cube up stays D2R's", LeftAct(-1, true, true, true, true, true).act == -1);
	CHECK("ctrl + click with the stash bind off stays D2R's", LeftAct(-1, true, true, false, true, false).act == -1);
	CHECK("ctrl + click from the stash stays D2R's", LeftAct(-1, true, false, true, true, false).act == -1);
	CHECK("a bound left click is never the quick route", !LeftAct(Stash, true, true, true, true, false).quick);
	CHECK("drop never runs from a left click", LeftAct(static_cast<int>(Act::Drop), false, true, true, true, false).act == -1);
	CHECK("no bind, no ctrl: D2R keeps the click", LeftAct(-1, false, true, true, true, false).act == -1);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
