// Host check of common/ethereal_corruption.h, and of the row a right click picks for an ethereal and a plain item.
#include "ethereal_corruption.h"
#include "shard_odds.h"

#include <cstdio>
#include <vector>

using namespace pd2rx;

static int g_fail = 0;
static void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}

int main() {
	uint8_t plain[0x160] {}, kept[0x160] {}, other[0x160] {};
	kept[ethereal::CubeOutputFlags] = 4;
	other[ethereal::CubeOutputFlags] = 0xfb;
	other[ethereal::CubeOutputFlags + 1] = 0xff;
	Check(!ethereal::RowMakesEthereal(plain), "a row without output flags makes no ethereal item");
	Check(ethereal::RowMakesEthereal(kept), "output `eth` makes an ethereal item");
	Check(!ethereal::RowMakesEthereal(other), "every other output flag makes no ethereal item");

	// The rows of an ethereal item: the `eth` row takes it, then the plain row, which asks for neither, does too
	const std::vector<shard::Row> rows {{.op = shard::OpRoll, .rollMin = 1, .rollMax = 1000},
	                                    {.op = shard::OpOutcome, .value = 250, .kind = shard::Kind::Rare, .record = kept},
	                                    {.op = shard::OpOutcome, .value = 250, .kind = shard::Kind::Rare, .record = plain},
	                                    {.op = shard::OpOutcome, .value = 1000, .kind = shard::Kind::Bonus, .record = plain}};
	Check(shard::MakePlan(rows, false).refusal == shard::Refusal::None, "both rows together are no refusal");
	bool first = true;
	for (int roll = 1; roll <= 250; ++roll) {
		first = first && shard::Pick(rows, roll)->record == kept;
	}
	Check(first, "every rare roll of an ethereal item takes the `eth` row");
	Check(shard::Pick(rows, 251)->kind == shard::Kind::Bonus, "the next roll is the next outcome");
	const shard::Odds odds = shard::Count(rows, rows[0]);
	Check(odds.rolls[static_cast<int>(shard::Kind::Rare)] == 250 && odds.rolls[static_cast<int>(shard::Kind::Bonus)] == 750,
	      "the second row of the same value adds nothing to the odds");
	return g_fail == 0 ? 0 : 1;
}
