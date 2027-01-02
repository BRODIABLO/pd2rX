// Blade Shield leeches a quarter of the attacker's life and mana leech, as in PD2 (BRODIABLO/Diablo#2179); no other hit
// changes.
#include "../common/blade_shield_leech.h"

#include <cstdio>
#include <cstdlib>

using namespace pd2::blade_shield;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

}  // namespace

int main() {
	Check(Leech(12, true) == 3, "12% leech gives Blade Shield 3%");
	Check(Leech(7, true) == 1, "7% leech gives Blade Shield 1%, rounded down");
	Check(Leech(3, true) == 0 && Leech(0, true) == 0, "under 4% leech gives Blade Shield none");
	bool asPd2 = true;
	for (uint32_t leech = 0; leech <= 1000; ++leech) {
		asPd2 = asPd2 && Leech(leech, true) == ((2 * leech) >> 2) >> 1;
	}
	Check(asPd2, "the quarter is PD2's: added twice, / 4, / 2");
	Check(Leech(12, false) == 12 && Leech(7, false) == 7 && Leech(3, false) == 3, "another hit keeps its leech");

	Hits hits;
	const bool attack = hits.BeginEvents();
	Check(!hits.Current(), "an Attack hit is not Blade Shield's");
	hits.EndEvents(attack);

	const bool apply = hits.BeginApply();
	const bool events = hits.BeginEvents();
	Check(hits.Current(), "the hit of Blade Shield's hit apply is Blade Shield's");
	const bool nested = hits.BeginEvents();
	Check(!hits.Current(), "a hit inside Blade Shield's hit is not Blade Shield's");
	hits.EndEvents(nested);
	Check(hits.Current(), "Blade Shield's hit is its own again after the hit inside it");
	hits.EndEvents(events);
	hits.EndApply(apply);
	Check(!hits.Current(), "nothing is Blade Shield's after its hit");

	const bool without = hits.BeginApply();  // a hit apply that returns before HitEvents
	hits.EndApply(without);
	const bool later = hits.BeginEvents();
	Check(!hits.Current(), "a hit apply without a hit leaves no mark for the next hit");
	hits.EndEvents(later);

	std::printf("%s\n", g_failures == 0 ? "blade_shield_leech_check: ok" : "blade_shield_leech_check: FAILED");
	return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
