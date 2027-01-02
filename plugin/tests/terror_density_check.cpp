// A Hell Terror Zone room takes PD2's corrupted-zone density, and the level's own density comes back after it (#2401).
#include "maps/terror_density.h"

#include <cstdio>

using namespace terror_density;

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	uint32_t den = 520;
	const auto during = [&den](uint8_t difficulty, int32_t level, bool terrorized) {
		den = 520;
		const RoomDensity room(&den, difficulty, level, terrorized);
		return den;
	};

	check("Blood Moor holds 3.5 times its monsters", during(Hell, 2, true) == 1820);
	check("its own density comes back after the room", den == 520);
	check("a zone that is not terrorized keeps its density", during(Hell, 2, false) == 520);
	check("Normal and Nightmare keep their density", during(0, 2, true) == 520 && during(1, 2, true) == 520);
	check("the cows keep their density, as in PD2", during(Hell, 39, true) == 520);
	check("a level PD2 never corrupts keeps its density", during(Hell, 45, true) == 520 && during(Hell, 171, true) == 520);
	check("no monster region is no change", !RoomDensity(nullptr, Hell, 2, true).Raised());
	bool once = true, denser = true;
	for (const Zone& a : Zones) {
		int seen = 0;
		for (const Zone& b : Zones) {
			seen += a.level == b.level ? 1 : 0;
		}
		once = once && seen == 1;
		denser = denser && a.by >= 1.0f && a.by <= 4.5f;
	}
	check("each level stands once", once);
	check("no zone is thinner than its normal version", denser);
	return fail;
}
