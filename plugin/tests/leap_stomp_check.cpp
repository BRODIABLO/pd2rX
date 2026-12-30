// Host self-check of generic/leap_stomp.h (BRODIABLO/Diablo#1984): which stomp a landing starts, once per landing.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target leap_stomp_check
#include "generic/leap_stomp.h"

#include <cstdio>
#include <cstring>

int main() {
	using namespace pd2::leap_stomp;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	const auto is = [](const char* got, const char* want) { return got != nullptr && std::strcmp(got, want) == 0; };
	Landings unit;
	unit.Takeoff(7, 1000);
	check("a Leap lands with its own stomp", is(unit.Land(7, 1400), "leapstomp_hd1"));
	check("the takeoff is used once: the next landing is a Leap Attack's", is(unit.Land(7, 1900), "warstomp_hd1"));
	check("a landing with no Leap takeoff is a Leap Attack's", is(unit.Land(8, 2000), "warstomp_hd1"));
	unit.Takeoff(7, 3000);
	check("another unit's landing does not use it", is(unit.Land(8, 3100), "warstomp_hd1"));
	check("and the leaper still lands as a Leap", is(unit.Land(7, 3400), "leapstomp_hd1"));
	// A held button: the next takeoff follows the landing by a few milliseconds, twenty times in a row.
	bool all = true;
	for (uint64_t t = 10000; t < 20000; t += 500) {
		unit.Takeoff(7, t);
		all = all && is(unit.Land(7, t + 490), "leapstomp_hd1");
	}
	check("twenty Leaps in a row each get the Leap stomp", all);
	unit.Takeoff(7, 30000);
	check("a Leap that never landed does not colour a later landing", is(unit.Land(7, 30000 + FlightMs + 1), "warstomp_hd1"));
	for (uint64_t id = 100; id < 140; ++id) {
		unit.Takeoff(id, 40000 + id);
	}
	check("more leapers than slots: the newest is kept", is(unit.Land(139, 40200), "leapstomp_hd1"));
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
