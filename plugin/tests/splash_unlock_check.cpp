// Host self-check of plugin/core-rules/splash_unlock/unlock_rule.h: the Corpsefire unlock (BRODIABLO/Diablo#1359).
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target splash_unlock_check
#include "splash_unlock/unlock_rule.h"

#include <cstdio>

using namespace pd2rx::splash;

namespace {

int failures = 0;

void check(const char* what, bool ok) {
	if (!ok) {
		std::printf("FAIL %s\n", what);
		++failures;
	}
}

}  // namespace

int main() {
	check("Corpsefire: the superunique flag and row 40", IsCorpsefire(0x02 | 0x08, 40));
	check("his minion is not him", !IsCorpsefire(0x10, 40));
	check("another superunique is not him", !IsCorpsefire(0x02, 41));
	check("an ordinary monster is not him", !IsCorpsefire(0x00, 40));
	check("T0 in the Den goes to T1", CorpsefireUnlock(8, 0, 1) == Unlock::Grant);
	check("a negative saved tier reads as T0", CorpsefireUnlock(8, -3, 50) == Unlock::Grant);
	for (int32_t tier = 1; tier <= MaxTier; ++tier) {
		check("T1 and above keep their tier", CorpsefireUnlock(8, tier, 90) == Unlock::Keep);
	}
	check("T0 in the Blood Moor keeps T0", CorpsefireUnlock(2, 0, 30) == Unlock::Outside);
	check("T0 in town keeps T0", CorpsefireUnlock(1, 0, 30) == Unlock::Outside);
	check("a player with no level keeps T0", CorpsefireUnlock(-1, 0, 30) == Unlock::Outside);
	check("the tier job writes in the game Corpsefire died in", JobStillApplies(true, 3, 3));
	check("the tier job skips another game", !JobStillApplies(true, 4, 3));
	check("the tier job skips when no host game is left", !JobStillApplies(false, 0, 0));
	if (failures == 0) {
		std::printf("splash_unlock_check: ok\n");
	}
	return failures == 0 ? 0 : 1;
}
