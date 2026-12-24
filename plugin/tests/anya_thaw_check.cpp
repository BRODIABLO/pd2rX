// Host self-check of core-rules/skill/anya_thaw.h (BRODIABLO/Diablo#1378).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target anya_thaw_check
#include "skill/anya_thaw.h"

#include <cstdio>

int main() {
	using namespace pd2::anyathaw;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("no potion on an open quest thaws", OnTouch(false, true, false, false) == Touch::Thaw);
	check("a potion keeps the native thaw", OnTouch(true, true, false, false) == Touch::Stock);
	check("a potion keeps the native answer on a done quest",
	      OnTouch(true, true, true, false) == Touch::Stock && OnTouch(true, true, false, true) == Touch::Stock);
	check("a player who already freed her does nothing",
	      OnTouch(false, true, true, false) == Touch::Nothing && OnTouch(false, true, false, true) == Touch::Nothing);
	check("an unreadable record keeps the native answer", OnTouch(false, false, false, false) == Touch::Stock);
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
