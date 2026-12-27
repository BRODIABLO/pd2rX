// Which console `core-ui stash` requests are refused while the pause menu is up (BRODIABLO/Diablo#1733).
#include "stash_tabs/console_pause.h"
#include <cstdio>
#include <initializer_list>

int main() {
	using stash_console::PauseRefuses;
	int failed = 0;
	const auto check = [&failed](bool ok, const char* what, int request) {
		if (!ok) {
			std::printf("FAIL: %s (request %d)\n", what, request);
			++failed;
		}
	};
	// personal, materials, maps, bossing, Gems / Runes, the first and the last page
	for (const int request : {1, 2, 3, 4, static_cast<int>(stash_console::CombinedGems), 101, 1100}) {
		check(PauseRefuses(request, true), "an opening request is refused over the pause menu", request);
		check(!PauseRefuses(request, false), "an opening request runs with no pause menu", request);
	}
	check(!PauseRefuses(stash_console::Count, true), "count opens nothing, so the pause menu does not stop it", 6);
	check(!PauseRefuses(stash_console::Count, false), "count runs with no pause menu", 6);
	return failed ? 1 : 0;
}
