// Which deaths are Chaos Sanctuary's seal sweep (BRODIABLO/Diablo#1593): only those inside the sweep itself.
#include "../core-rules/loot_rules.h"

#include <cstdio>

namespace {

constexpr auto Runs(uint8_t swept, uint8_t done, uint8_t diablo) -> bool {
	uint8_t quest[0x40] {};
	quest[0x33] = swept;
	quest[0x21] = done;
	quest[0x31] = diablo;
	return SealSweepRuns(quest);
}

static_assert(!SealSweepRuns(nullptr));
static_assert(!Runs(0, 0, 0));  // before the fifth seal
static_assert(Runs(1, 0, 0));   // the sweep is killing
static_assert(!Runs(1, 1, 0));  // it is over, Diablo is on his way
static_assert(!Runs(1, 0, 1));  // Diablo is out

}  // namespace

auto main() -> int {
	std::puts("seal sweep states: ok");
	return 0;
}
