// Host self-check of plugin/common/charge_hit.h: PD2 srvdo 170's charge-up hit rules.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target charge_hit_check
#include "charge_hit.h"

#include <cstdio>

namespace ch = pd2::charge_hit;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	CHECK("a plain hit counts", ch::Counts(0x1));
	CHECK("a miss does not count", !ch::Counts(0x0));
	CHECK("a hit with 0x10 does not count", !ch::Counts(0x11));
	CHECK("a hit with 0x80 does not count", !ch::Counts(0x81));
	CHECK("a hit with 0x8000 does not count", !ch::Counts(0x8001));
	CHECK("a hit with 0x200 does not count", !ch::Counts(0x201));
	CHECK("a hit with knockback (0x8) still counts", ch::Counts(0x9));

	CHECK("first charge from nothing", ch::ChargesToAdd(0, 0) == 1);
	CHECK("shared 2 tops a new skill up to 3", ch::ChargesToAdd(0, 2) == 3);
	CHECK("own 1, shared 1: one more", ch::ChargesToAdd(1, 1) == 1);
	CHECK("own 2, shared 2: to 3", ch::ChargesToAdd(2, 2) == 1);
	CHECK("never above 3", ch::ChargesToAdd(3, 3) == 0);

	CHECK("effects on the first charge", ch::RunsProgressiveEffects(1, 1, 321));
	CHECK("no effects on a later charge", !ch::RunsProgressiveEffects(1, 2, 321));
	CHECK("no effects without an added charge", !ch::RunsProgressiveEffects(0, 1, 321));
	CHECK("no effects for progressive_steal", !ch::RunsProgressiveEffects(1, 1, 319));

	CHECK("a miss takes the added charges back", ch::TakeBack(3, 2) == 1);
	CHECK("a miss on a new list drops it", ch::TakeBack(1, 1) == 0);
	CHECK("nothing added, nothing taken", ch::TakeBack(2, 0) == 2);

	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
