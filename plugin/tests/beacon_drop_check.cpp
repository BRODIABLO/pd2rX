// Host self-check of common/beacon.h (BRODIABLO/Diablo#913).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target beacon_drop_check
#include "beacon.h"

#include <cstdio>

int main() {
	using namespace pd2rx::beacon;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("Hell Baal only", IsHellBaal(544, 2) && !IsHellBaal(544, 1) && !IsHellBaal(544, 0) && !IsHellBaal(543, 2));
	check("solo without a Beacon drops", ShouldDrop(1, 0));
	check("solo holder gets none", !ShouldDrop(1, 1));
	check("one of two without drops", ShouldDrop(2, 1));
	check("every player holds: none", !ShouldDrop(8, 8));
	check("no player seen: none", !ShouldDrop(0, 0));
	check("code is 'boh '", Code == (static_cast<uint32_t>('b') | 'o' << 8 | 'h' << 16 | ' ' << 24));
	return fail;
}
