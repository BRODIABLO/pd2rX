// Host self-check of the Soul tier gate in core-events/cube_ops.h (BRODIABLO/Diablo#917).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target soul_gate_check
#include "cube_ops.h"

#include <cstdio>
#include <set>

namespace {

int fail = 0;

void check(const char* name, bool ok) {
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
	fail += ok ? 0 : 1;
}

constexpr int32_t First = 701;  // AmaSummon

auto TierOf(std::set<int32_t> held) -> int {
	return pd2rx::soul::BeaconTier(First, [&](int32_t skill) { return held.count(skill) ? 1 : 0; });
}

}  // namespace

int main() {
	const auto Allows = [](int32_t grants, std::set<int32_t> held) {
		return pd2rx::soul::Allows(grants, [&](int32_t skill) { return held.count(skill) ? 1 : 0; });
	};
	check("a Beacon with no Soul is tier 0", TierOf({}) == 0);
	check("AmaSummon is tier 1", TierOf({701}) == 1);
	check("AmaSummon10 is tier 10", TierOf({710}) == 10);
	check("another line's skill is ignored", TierOf({711, 54}) == 0);
	check("two tiers held: unreadable", TierOf({701, 702}) == -1);
	check("unlock on an empty Beacon runs", Allows(701, {}));
	check("a second unlock is refused", !Allows(701, {701}) && !Allows(701, {705}));
	check("tier 1 to 2 runs", Allows(702, {701}));
	check("tier 9 to 10 runs", Allows(710, {709}));
	check("a wrong-tier upgrade is refused", !Allows(703, {701}) && !Allows(702, {702}) && !Allows(705, {}));
	check("past tier 10 is refused", !Allows(711, {710}) && !Allows(710, {710}));
	check("a Beacon holding two tiers is refused", !Allows(703, {701, 702}));
	check("SorSummon is tier 1 of its own line", pd2rx::soul::LineOf(712) == 712 && pd2rx::soul::LineOf(721) == 712);
	check("the Sorceress unlock runs", Allows(712, {}));
	check("the Sorceress upgrades run", Allows(713, {712}) && Allows(721, {720}));
	check("a second Sorceress unlock is refused", !Allows(712, {712}));
	check("past the Sorceress tier 10 is refused", !Allows(722, {721}));
	check("an Amazon Beacon does not upgrade to a Sorceress tier", !Allows(713, {701}));
	check("a skill outside every line is no Soul grant", pd2rx::soul::LineOf(54) == 0 && pd2rx::soul::LineOf(700) == 0 &&
	                                                      pd2rx::soul::LineOf(711) == 0 && pd2rx::soul::LineOf(722) == 0 &&
	                                                      pd2rx::soul::LineOf(710) == 701);
	return fail;
}
