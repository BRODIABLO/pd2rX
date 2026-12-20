// Host self-check of core-rules/golden_bird.h (BRODIABLO/Diablo#855).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target golden_bird_check
#include "skill/golden_bird.h"

#include <cstdio>

int main() {
	using namespace pd2::goldenbird;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("only Alkor's hand-in message starts it", IsHandIn(0xfe, 0x216) && !IsHandIn(0xfe, 0x21a) && !IsHandIn(0xfe, 0x215) &&
	                                                      !IsHandIn(0xfd, 0x216) && !IsHandIn(0, 0));
	check("a hand-in is fresh with no flag set", CanTurnIn(false, false));
	check("a pending or paid reward is not a fresh hand-in", !CanTurnIn(true, false) && !CanTurnIn(false, true) && !CanTurnIn(true, true));
	check("a fresh hand-in that made the reward pending is claimed", ShouldClaim(true, true, false));
	check("no claim when the hand-in did not make it pending (no Bird)", !ShouldClaim(true, false, false));
	check("no claim for a reward that was already pending", !ShouldClaim(false, true, false));
	check("no claim once granted", !ShouldClaim(true, true, true) && !ShouldClaim(false, false, true));
	check("Alkor on a fresh quest runs Meshif's trade first", ShouldSwapAtAlkor(0xfe, false, false));
	check("no swap while the reward is pending", !ShouldSwapAtAlkor(0xfe, true, false));
	check("no swap once granted", !ShouldSwapAtAlkor(0xfe, false, true) && !ShouldSwapAtAlkor(0xfe, true, true));
	check("no swap at Meshif or Cain", !ShouldSwapAtAlkor(MeshifClass, false, false) && !ShouldSwapAtAlkor(0xf5, false, false));
	check("the swap asks Meshif's figurine trade", MeshifClass == 0x108 && TradeMessage == 0x211);
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
