// A normal hit's crushing blow through the loader's event leaves the life, and credits the damage meter, exactly as
// PD2's own write did (BRODIABLO/Diablo#1555).
#include "../core-rules/item/blow_life.h"
#include "dps_credit_v1.h"

#include <cstdio>

namespace {

int g_failed = 0;

void Expect(int32_t got, int32_t want, const char* what) {
	if (got != want) {
		std::printf("FAIL %s: got %d, want %d\n", what, got, want);
		++g_failed;
	}
}

}  // namespace

int main() {
	using itemrules::BlowLifeTaken;
	using itemrules::BlowToCredit;
	using pd2r::dps::CrushingBlowCredit;

	Expect(BlowLifeTaken(2560000, 160000.0), 160000, "a whole blow: the blow");
	Expect(BlowLifeTaken(2399048, 149940.5), 149941, "a fraction of 1/256 life counts for the blow");
	Expect(BlowLifeTaken(1, 0.125), 1, "a blow under 1/256 life takes the last one");
	Expect(BlowLifeTaken(1000, 5000.0), 1000, "a blow above the life: the life, no more");
	Expect(BlowLifeTaken(1000, 0.0), 0, "no blow: nothing");

	// Every life and divisor: the life left and the credit are those of PD2's write.
	int32_t lifeWrong = 0, creditWrong = 0;
	for (int32_t life = 1; life < 200000; life += 37) {
		for (const double divisor : {8.0, 9.4, 10.0, 12.0, 15.0, 30.0, 45.0, 1070.0}) {
			for (const int32_t resist : {-50, 0, 33, 50, 99}) {
				const double full = life / divisor;
				const double blow = full - static_cast<int32_t>(full) * resist / 100;
				const int32_t left = std::max(static_cast<int32_t>(life - blow), 0);
				const int32_t damage = BlowLifeTaken(life, blow);
				lifeWrong += life - damage != left;
				creditWrong += CrushingBlowCredit(BlowToCredit({true, damage, blow}, damage), life - damage) !=
				               CrushingBlowCredit(blow, left);
			}
		}
	}
	Expect(lifeWrong, 0, "lives that differ from PD2's write");
	Expect(creditWrong, 0, "credits that differ from PD2's");

	Expect(CrushingBlowCredit(BlowToCredit({true, 512, 511.5}, 512), 100000), 1, "a hit's blow credits PD2's amount, not the rounded one");
	Expect(CrushingBlowCredit(BlowToCredit({true, 512, 511.5}, 2560), 100000), 10, "an amount another plugin set is credited");
	Expect(CrushingBlowCredit(BlowToCredit({false, 512, 511.5}, 512), 100000), 2, "Smite's blow credits the event's amount");

	if (g_failed != 0) {
		return 1;
	}
	std::printf("blow_life_check passed\n");
	return 0;
}
