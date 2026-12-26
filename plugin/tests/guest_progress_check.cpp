// A TCP/IP guest's own progress (BRODIABLO/Diablo#1674): what the host and the guest accept from each other, and that no
// message counts twice or reaches another player's entry. The host's table is keyed by the player its connection plays.
#include "guest_progress/progress.h"

#include <cstdio>

using namespace pd2::guest_progress;

namespace {

int failures = 0;
void check(const char* label, bool ok) {
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", label);
	failures += !ok;
}

template <size_t N>
auto Shown(const char (&text)[N], Look& look) -> bool {
	return ParseLook(text, N, false, look);
}

}  // namespace

int main() {
	constexpr uint64_t Game = 5;
	const ProgressSession one {1}, two {2}, three {3};

	check("a profile that does not open gives a reason, whatever else started",
	      OffReason(false, false) && OffReason(false, true) && std::strstr(OffReason(false, true), "profile could not be opened"));
	check("a part that did not start gives another, and a working one none",
	      OffReason(true, false) && std::strcmp(OffReason(true, false), OffReason(false, false)) != 0 && !OffReason(true, true));

	Claim claim {.home = 5};
	check("a home act 0 to 5 is a claim", ParseClaim(&claim, sizeof(claim))->home == 5);
	claim.home = 6;
	check("another act, size or a set reserved byte is refused",
	      !ParseClaim(&claim, sizeof(claim)) && !ParseClaim(&claim, 7) && !ParseClaim(nullptr, 0) &&
	      !ParseClaim((claim = {.home = 1, .reserved = {1}}, &claim), sizeof(claim)));

	Guests guests;
	auto* a = guests.Join(Game, 7, one, 1000);
	auto* b = guests.Join(Game, 8, two, 1000);
	check("two guests have an entry each, whatever their characters are called", a && b && a != b);
	check("a count goes to its own player only",
	      guests.Count(Game, 7, LanCounter::MonsterKills, 2) && a->report.counts[1] == 2 && b->report.counts[1] == 0);
	check("the host's player, a stranger and another game's player have no entry",
	      !guests.Count(Game, 1, LanCounter::MonsterKills, 1) && !guests.Count(Game + 1, 7, LanCounter::MonsterKills, 1));
	check("a counter outside the table is refused",
	      !guests.Count(Game, 7, LanCounter::PlaytimeSeconds, 1) && !guests.Count(Game, 7, LanCounter {}, 1));
	guests.Count(Game, 7, LanCounter::Deaths, UINT32_MAX);
	guests.Count(Game, 7, LanCounter::Deaths, 9);
	check("a count never wraps", a->report.counts[2] == UINT32_MAX);

	guests.AnswerHome(*a, 2, true);
	check("a home answer changes that guest's report only", a->report.asked == 1 && a->report.act == 2 && b->report.asked == 0);

	Guests::Time(*a, 4500);
	check("time played counts whole seconds since that guest's join", a->report.seconds == 3 && b->report.seconds == 0);
	guests.Forget(7);
	check("after a leave a late count or message finds nobody", !guests.Find(Game, 7) && !guests.Count(Game, 7, LanCounter::Deaths, 1));
	a = guests.Join(Game, 7, three, 1000);
	check("a rejoin starts a new session at zero", a && a->report.session == three && a->report.counts[1] == 0 && guests.Find(Game, 8));
	guests.Join(Game + 1, 7, one, 1000);
	check("a new game forgets the last one's guests", !guests.Find(Game, 7) && !guests.Find(Game, 8));
	for (uint32_t unit = 20; unit < 27; ++unit) guests.Join(Game + 1, unit, two, 1000);
	check("a ninth guest has no room", !guests.Join(Game + 1, 40, two, 1000));

	Report report {.session = one, .asked = 1, .act = 2, .granted = 1};
	report.counts[1] = 12;
	check("a report is read back", ParseReport(&report, sizeof(report))->counts[1] == 12);
	const auto refused = [&](auto spoil) {
		Report bad = report;
		spoil(bad);
		return !ParseReport(&bad, sizeof(bad));
	};
	check("a report without a session, of another size or with a value out of range is refused",
	      !ParseReport(&report, sizeof(report) - 1) && refused([](Report& r) { r.session = {}; }) &&
	      refused([](Report& r) { r.act = 6; }) && refused([](Report& r) { r.granted = 2; }) &&
	      refused([](Report& r) { r.reserved[1] = 1; }) && refused([](Report& r) { r.counts[0] = 1; }));

	HomeAsk ask;
	check("a report the guest did not ask for sets no home", !ask.Settles(report));
	ask.Ask(2, 0);
	check("the answer settles the request once", ask.Settles(report) && !ask.Settles(report));
	ask.Ask(2, 1);
	check("the earlier answer does not settle a new request", !ask.Settles(report));
	report.asked = 2;
	check("the new answer does", ask.Settles(report));
	ask.Ask(3, 2);
	report.asked = 3;
	check("an answer about another act does not", !ask.Settles(report));

	JoinName<int> named;
	check("no character before a join record", !named.Named("Ada") && !named.ThisGame("Ada"));
	named.Keep("Ada", 7);
	check("the join record's character is used again without reading the save",
	      named.ThisGame("Ada") && *named.ThisGame("Ada") == 7 && named.Named("Ada") && !named.Named("Bea"));
	named.GameLeft();
	check("after the game its report still has it, and the next join reads the save again",
	      named.Named("Ada") && !named.ThisGame("Ada"));

	JoinName<int> joins;
	joins.Keep("Ada", 7);
	const auto live = joins.FirstReport("Ada");
	check("a first report in the current game starts a live session", live.character && *live.character == 7 && !live.over);
	joins.GameLeft();
	const auto late = joins.FirstReport("Ada");
	check("a first report after the game left keeps its character and is not live", late.character && *late.character == 7 && late.over);
	joins.Keep("Bea", 8);
	const auto next = joins.FirstReport("Bea");
	check("the next join with another character is live for that character only",
	      next.character && *next.character == 8 && !next.over && !joins.FirstReport("Ada").character);
	joins.GameLeft();
	joins.Keep("Bea", 8);
	check("a rejoin with the same character is live again", joins.FirstReport("Bea").character && !joins.FirstReport("Bea").over);

	Look look;
	check("a backlight alone leaves the portal", Shown("aura-display 4", look) && look.aura == 4 && look.portal == -1);
	check("the full display sets both", Shown("aura-display 1 3 0", look) && look.aura == 1 && look.portal == 3);
	check("the account portal shows as Blue", Shown("aura-display 1 5 0", look) && look.portal == 3);
	check("the account footsteps and wings forms still set the rest",
	      Shown("aura-display 6 1 0 1", look) && look.aura == 6 && look.portal == 1 && Shown("aura-display 8 0 0 0 1", look) &&
	      look.aura == 8 && look.portal == 0);
	const Look before = look;
	check("an unknown choice or another text changes nothing",
	      !Shown("aura-display 9", look) && !Shown("aura-display 1 9 0", look) && !Shown("aura-display 1x3 0", look) &&
	      !Shown("time-bind 0123", look) && look.aura == before.aura && look.portal == before.portal);
	return failures == 0 ? 0 : 1;
}
