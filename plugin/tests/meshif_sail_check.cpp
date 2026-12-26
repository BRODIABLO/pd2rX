// Host self-check of core-rules/skill/meshif_sail.h (BRODIABLO/Diablo#1379).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target meshif_sail_check
#include "skill/meshif_sail.h"

#include <cstdio>

int main() {
	using namespace pd2::meshifsail;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("Meshif takes the step while Jerhyn is next", TakesJerhynsStep(0xd2, false, true));
	check("before Tyrael's portal, or once Jerhyn has spoken, Meshif is stock", !TakesJerhynsStep(0xd2, false, false));
	check("a completed quest leaves Meshif stock", !TakesJerhynsStep(0xd2, true, false) && !TakesJerhynsStep(0xd2, true, true));
	check("Jerhyn keeps his own step", !TakesJerhynsStep(JerhynClass, false, true));
	check("Act 3's Meshif and other NPCs never take it", !TakesJerhynsStep(0x108, false, true) && !TakesJerhynsStep(0, false, true));
	check("the step is Jerhyn's line 442 in The Seven Tombs", JerhynClass == 201 && JerhynLine == 442 && QuestIndex == 14);
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
