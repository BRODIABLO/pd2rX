// Blade Sentinel's attack rating (BRODIABLO/Diablo#1460): a Shadow owner never reaches D2R's player-only function and gets
// the number it computes for a monster; a player's sentinel keeps D2R's number.
#include "blade_sentinel.h"

#include <cstdio>

using namespace pd2r::blade_sentinel;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

}  // namespace

int main() {
	int stock = 0, stats = 0;
	const auto native = [&] { ++stock; return 1234; };
	const auto stat = [&](int32_t id) { ++stats; return id == StatToHit ? 700 : id == StatDexterity ? 60 : -1; };

	Check(OwnerRating(true, native, stat) == 965, "a monster owner gives its tohit + 5 x (dexterity - 7), as D2R computes it");
	Check(stock == 0, "a monster owner never reaches D2R's player-only attack rating");
	stats = 0;
	Check(OwnerRating(false, native, stat) == 1234 && stock == 1 && stats == 0, "a player owner keeps D2R's attack rating");
	return g_failures == 0 ? 0 : 1;
}
