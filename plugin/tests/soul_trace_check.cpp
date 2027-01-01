// Host self-check of core-events/ubers/soul_trace.h (BRODIABLO/Diablo#917): the gate, one line per Soul, the Inner Sight
// marks, and the text of both.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target soul_trace_check
#include "ubers/soul_trace.h"

#include <cstdio>
#include <cstring>

namespace {

namespace trace = pd2rx::soul_trace;
int fail = 0;

void check(const char* name, bool ok) {
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
	fail += ok ? 0 : 1;
}

template <typename Line>
auto Is(const Line& facts, const char* want) -> bool {
	char line[320];
	trace::Format(facts, line, sizeof(line));
	const bool same = std::strcmp(line, want) == 0;
	if (!same) {
		std::printf("     got  %s\n     want %s\n", line, want);
	}
	return same;
}

// One scan that meets `unit` with this reading.
auto Scan(trace::Reported& reported, uint64_t unit, bool complete) -> bool {
	reported.BeginScan();
	const bool due = reported.Due(unit, complete);
	reported.EndScan();
	return due;
}

}  // namespace

int main() {
	check("off with no variable", !trace::Enabled(nullptr) && !trace::Enabled(L""));
	check("off for 0 and for 10", !trace::Enabled(L"0") && !trace::Enabled(L"10"));
	check("on for 1", trace::Enabled(L"1"));

	check("amamon1 is tier 1 and amamon10 tier 10", trace::TierOf(1340) == 1 && trace::TierOf(1349) == 10);
	check("the classes beside them are no Soul", trace::TierOf(1339) == 0 && trace::TierOf(1350) == 0);

	const trace::Reading full {.classId = 1341, .unit = 57, .owner = "Vince", .level = 5, .baseLevel = 4, .passive = 75, .total = 95};
	check("the line names tier, owner, level and attack rating",
	      full.Complete() && Is(full, "soul-trace: Amazon Soul tier 2 (class 1341, unit 57) of Vince: Penetrate level 5 (base 4), "
	                                  "attack rating +75% from Penetrate, +95% in all"));
	const trace::Reading none {.classId = 1349, .unit = 9, .total = 0};
	check("a value that was not read is not a zero",
	      !none.Complete() && Is(none, "soul-trace: Amazon Soul tier 10 (class 1349, unit 9) of an unread owner: Penetrate level unread "
	                                   "(base unread), attack rating unread from Penetrate, +0% in all"));

	trace::Reported reported;
	check("a complete reading is written at once", Scan(reported, 1, true));
	check("and once only", !Scan(reported, 1, true) && !Scan(reported, 1, false));
	check("the next summon gets its own line", Scan(reported, 2, true));
	check("a reused unit id does too", Scan(reported, 1, true));
	int waits = 0;
	while (waits < 100 && !Scan(reported, 3, false)) {
		++waits;
	}
	check("an incomplete reading is retried, then written", waits == trace::Reported::Tries - 1);
	check("and not again", !Scan(reported, 3, true));
	reported.BeginScan();
	const bool first = reported.Due(4, true), second = reported.Due(5, true);
	reported.EndScan();
	check("two players' Souls both get a line", first && second);

	check("a Soul's Inner Sight on a monster is a mark", trace::IsMark(17, true, 1340, true) && trace::IsMark(17, true, 1349, true));
	check("another state of hers is not", !trace::IsMark(87, true, 1340, true));
	check("another monster's Inner Sight is not", !trace::IsMark(17, true, 1339, true) && !trace::IsMark(17, true, 1350, true));
	check("a player whose class has a Soul's number is not", !trace::IsMark(17, false, 1340, true));
	check("a target that is no monster is not", !trace::IsMark(17, true, 1340, false));
	trace::Mark mark {.soulClass = 1342, .soul = 57, .owner = "Vince", .skill = 8, .level = 6, .targetClass = 19, .target = 83,
	                  .stat = 31, .value = -165, .frames = 700};
	check("the Inner Sight line names the skill and the reached unit",
	      Is(mark, "soul-trace: Amazon Soul tier 3 (class 1342, unit 57) of Vince: Inner Sight (skill 8, level 6) reached monster 19 "
	               "(unit 83), carrying stat 31 -165 for 700 frames"));
	mark.owner = nullptr;
	check("a mark whose owner was not read says so",
	      Is(mark, "soul-trace: Amazon Soul tier 3 (class 1342, unit 57) of an unread owner: Inner Sight (skill 8, level 6) reached monster "
	               "19 (unit 83), carrying stat 31 -165 for 700 frames"));
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
