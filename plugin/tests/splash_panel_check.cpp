// Host self-check of the splash tier's panel line (BRODIABLO/Diablo#1361), plugin/core-ui/stat_buttons/splash_line_text.h.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target splash_panel_check
#include "stat_buttons/splash_line_text.h"

#include <cstdio>
#include <cstring>

static int g_fail = 0;
#define CHECK(name, cond) do { if (cond) { std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

namespace {

auto Line(int32_t tier, int32_t own, int32_t types) -> const char* {
	static char text[64];
	splash_line::Text(tier, own, types, text, sizeof(text));
	return text;
}

}  // namespace

int main() {
	CHECK("T0 with no bonus", std::strcmp(Line(0, 0, 0), "Splash Tier 0 : 20%, radius 1") == 0);
	CHECK("+20 on the unit adds 1", std::strcmp(Line(3, 20, 0), "Splash Tier 3 : 50%, radius 3") == 0);
	CHECK("+20 on the weapon's types adds 1", std::strcmp(Line(6, 0, 20), "Splash Tier 6 : 80%, radius 4") == 0);
	CHECK("each source rounds down alone", splash_line::TotalRadius(9, 19, 19) == 5);
	CHECK("both sources add up", std::strcmp(Line(9, 40, 20), "Splash Tier 9 : 100%, radius 8") == 0);
	CHECK("a tier past the ladder reads as T9", std::strcmp(Line(12, 0, 0), "Splash Tier 9 : 100%, radius 5") == 0);
	return g_fail ? 1 : 0;
}
