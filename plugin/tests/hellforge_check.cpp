// Host self-check of core-rules/skill/hellforge.h (BRODIABLO/Diablo#1380).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target hellforge_check
#include "skill/hellforge.h"

#include <cstdio>

int main() {
	using namespace pd2::hellforge;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("an empty forge breaks once Hephasto is dead", BreaksOnClick(true, false, false, 1, ModeEmpty));
	check("a forge that already holds the soulstone breaks too", BreaksOnClick(true, false, false, 1, ModeStone));
	check("nothing breaks while Hephasto lives",
	      !BreaksOnClick(true, false, false, 0, ModeEmpty) && !BreaksOnClick(true, false, false, 0, ModeStone));
	check("a player who finished the quest breaks nothing",
	      !BreaksOnClick(true, true, false, 1, ModeEmpty) && !BreaksOnClick(true, false, true, 1, ModeEmpty));
	check("a second click on the broken forge gives nothing", !BreaksOnClick(true, false, false, 1, ModeBroken));
	check("a click while the soulstone is being laid is stock's", !BreaksOnClick(true, false, false, 1, 1));
	check("a quest not yet open breaks nothing", !BreaksOnClick(false, false, false, 1, ModeEmpty));
	check("a second Hephasto death in the same game changes nothing", BreaksOnClick(true, false, false, 2, ModeEmpty));
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
