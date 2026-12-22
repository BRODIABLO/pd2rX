// Host check of the splash ladder's cube upgrades (BRODIABLO/Diablo#1360): what a recipe input takes off stacks.
#include "splash_cube/splash_cube.h"

#include <cstdio>

namespace sc = pd2rx::splashcube;

static int g_failed = 0;

static void Check(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL %s\n", what);
		++g_failed;
	}
}

int main() {
	{
		const sc::Stack singles[] {{1, 1}, {2, 0}, {3, 1}};
		sc::Debits d;
		Check(sc::Take(singles, 3, 3, d), "three single items fill 3");
		Check(d.count == 3 && d.units == 3 && d.item[1].quantity == 1, "a quantity of 0 counts as one");
	}
	{
		const sc::Stack mixed[] {{10, 4}, {11, 20}, {12, 7}};
		sc::Debits d;
		Check(sc::Take(mixed, 3, 10, d), "mixed gem stacks fill 10");
		Check(d.count == 2 && d.units == 10, "the third stack is left alone");
		Check(d.item[0].unitId == 10 && d.item[0].quantity == 4, "the first stack is taken whole");
		Check(d.item[1].unitId == 11 && d.item[1].quantity == 6, "the second keeps what is not needed");
		const sc::Stack rune[] {{20, 5}};
		Check(sc::Take(rune, 1, 1, d), "a second input adds to the same press");
		Check(d.count == 3 && d.units == 11 && d.item[2].quantity == 1, "one rune off a stack of five");
	}
	{
		const sc::Stack short_[] {{1, 2}, {2, 2}};
		sc::Debits d;
		Check(!sc::Take(short_, 2, 5, d), "too few units is refused");
		Check(!sc::Take(short_, 0, 1, d), "no matched item is refused");
	}
	{
		sc::Stack many[sc::MaxDebits + 1];
		for (int i = 0; i <= sc::MaxDebits; ++i) {
			many[i] = {static_cast<uint32_t>(i), 1};
		}
		sc::Debits d;
		Check(!sc::Take(many, sc::MaxDebits + 1, sc::MaxDebits + 1, d), "more debits than the array holds is refused");
	}
	if (g_failed == 0) {
		std::printf("splash_cube_check: ok\n");
	}
	return g_failed == 0 ? 0 : 1;
}
