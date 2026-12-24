// Host self-check of core-rules/skill/hellforge.h (BRODIABLO/Diablo#1380).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target hellforge_check
#include "skill/hellforge.h"

#include <cstdio>

int main() {
	using namespace pd2::hellforge;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("an empty forge breaks once Hephasto is dead", BreaksOnClick(true, false, false, true, ModeEmpty));
	check("a forge that already holds the soulstone breaks too", BreaksOnClick(true, false, false, true, ModeStone));
	check("nothing breaks while Hephasto lives",
	      !BreaksOnClick(true, false, false, false, ModeEmpty) && !BreaksOnClick(true, false, false, false, ModeStone));
	check("a player who finished the quest breaks nothing",
	      !BreaksOnClick(true, true, false, true, ModeEmpty) && !BreaksOnClick(true, false, true, true, ModeEmpty));
	check("a second click on the broken forge gives nothing", !BreaksOnClick(true, false, false, true, ModeBroken));
	check("a click while the soulstone is being laid is stock's", !BreaksOnClick(true, false, false, true, 1));
	check("a quest not yet open breaks nothing", !BreaksOnClick(false, false, false, true, ModeEmpty));
	check("a death counts in its own game only", HephastoDead(7, 7) && !HephastoDead(8, 7));
	check("no game and no death never match", !HephastoDead(0, 0) && !HephastoDead(7, 0));
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
