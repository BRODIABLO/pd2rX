// Host self-check of plugin/core-rules/skill/whirlwind_follow.h (BRODIABLO/Diablo#1430): where a cursor and a stick aim a
// spin, when a hold lapses, when the cost is due, and that a repeated aim is never the same command twice. Of whirlwind_watch.h:
// which turn another client draws, how long it holds a spin, and which clients the host tells.
#include "../core-rules/skill/whirlwind_follow.h"
#include "../core-rules/skill/whirlwind_watch.h"

#include <cstdio>

using namespace pd2r::whirlwind_follow;

static int g_fail = 0;
#define CHECK(name, cond) do { if (cond) { std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	const Point from {1000, 2000};

	Heading heading;
	CHECK("no heading: a cursor on the character aims at the character", (CursorAim(from, {1001, 2001}, heading) == from));
	CHECK("a far cursor is the aim", (CursorAim(from, {1010, 2000}, heading) == Point {1010, 2000}));
	CHECK("a near cursor keeps the heading", (CursorAim(from, {1000, 2003}, heading) == Point {1008, 2000}));
	CHECK("just past the radius turns", (CursorAim(from, {1000, 2004}, heading) == Point {1000, 2004}));
	CHECK("a distant cursor is brought in reach", (CursorAim(from, {1000, 1900}, heading) == Point {1000, 1960}));
	CHECK("a cursor across the map does not overflow", (CursorAim(from, {65535, 2000}, heading) == Point {1040, 2000}));

	Heading stick;
	CHECK("a resting stick with no heading stays", (StickAim(from, 0.1F, 0.1F, stick) == from));
	CHECK("up is up the screen", (StickAim(from, 0.0F, 1.0F, stick) == Point {993, 1993}));
	CHECK("right is right on the screen", (StickAim(from, 1.0F, 0.0F, stick) == Point {1007, 1993}));
	CHECK("down is down the screen", (StickAim(from, 0.0F, -0.5F, stick) == Point {1007, 2007}));
	CHECK("left is left on the screen", (StickAim(from, -1.0F, 0.0F, stick) == Point {993, 2007}));
	CHECK("a released stick keeps the heading", (StickAim(from, 0.0F, 0.0F, stick) == Point {993, 2007}));

	CHECK("a repeated aim moves", !(Distinct(from, from) == from) && (Distinct(from, {1, 1}) == from));
	CHECK("and back", (Distinct(from, Distinct(from, from)) == from));

	CHECK("zero is never sent", !Sendable({0, 5}) && !Sendable({5, 0}) && !Sendable({-1, 5}) && !Sendable({65536, 5}) && Sendable(from));
	CHECK("the host takes 50 subtiles, not 51", HostAccepts(from, {1050, 2000}) && !HostAccepts(from, {1051, 2000}));

	const int unit = 0, other = 0;
	HostSpin spin;
	CHECK("no spin yet", !spin.Continues(&unit, 0));
	spin.Start(&unit, 100);
	CHECK("late aims do not end a spin, a second of silence does", spin.Held(100 + HostSilenceFrames) && !spin.Held(101 + HostSilenceFrames));
	spin.seen = spin.aimed = 104;
	CHECK("an aim renews it", spin.Held(104 + HostSilenceFrames) && spin.Continues(&unit, 105) && !spin.Continues(&other, 105));
	CHECK("a gap is a new spin", !spin.Continues(&unit, 105 + SpinGapFrames));
	CHECK("the cast's own cost covers 25 frames", !spin.ChargeDue(124) && spin.ChargeDue(125));
	CHECK("then once per 25 frames", !spin.ChargeDue(126) && !spin.ChargeDue(149) && spin.ChargeDue(150));
	spin.Start(&unit, 0xFFFFFFF0U);
	CHECK("the frame counter may wrap", spin.Held(0xFFFFFFF0U + 3) && !spin.ChargeDue(0xFFFFFFFFU) && spin.ChargeDue(9));

	// A spin nobody watches is the game's: the host may end one by silence only after a mark or an aim
	HostSpin plain;
	plain.Start(&unit, 100);
	CHECK("a spin without a mark is not watched", !plain.watched);
	plain.Mark(&unit, 101, true);
	CHECK("a mark during the spin watches it", plain.watched && plain.Held(105) && !plain.released);
	HostSpin early;
	early.Mark(&unit, 100, false);
	CHECK("a waiting mark is no spin", !early.Continues(&unit, 100) && !early.watched);
	early.Start(&unit, 103);
	CHECK("a mark that came first watches its spin", early.watched && early.Continues(&unit, 104));
	early.Start(&unit, 120);
	CHECK("and only that one", !early.watched);
	early.Mark(&unit, 200, false);
	early.Start(&unit, 201 + MarkFrames);
	CHECK("an old mark is void", !early.watched);
	early.Mark(&unit, 300, false);
	early.Start(&other, 301);
	CHECK("a mark is its sender's", !early.watched);
	CHECK("no aim is the mark", Sendable(WatchedMark) && !HostAccepts(from, WatchedMark));

	constexpr uint32_t F1 = 0x70, F2 = 0x71;
	CastSource source;
	CHECK("a cast nothing explains has no source", source.Cast(false, 1000) == Source::None);
	source.ButtonDown(1000);
	CHECK("a button that has Whirlwind casts it", source.Cast(false, 1010) == Source::Button);
	CHECK("not long after", source.Cast(false, 1500) == Source::None);
	source.KeyDown(F1, 2000);
	source.Selected(true, 2000);
	CHECK("a key whose event selects Whirlwind casts it", source.Cast(false, 2000) == Source::Key && source.key == F1);
	CHECK("again while it is held", source.Cast(true, 9000) == Source::Key);
	CHECK("a released key casts nothing", source.Cast(false, 9100) == Source::None);
	source.KeyDown(F2, 9200);
	source.Selected(false, 9200);
	CHECK("another key keeps Whirlwind's", source.key == F1 && source.Cast(true, 9300) == Source::Key);
	source.KeyDown(F1, 9400);
	source.Selected(false, 9400);
	CHECK("a key bound to another skill is forgotten", source.key == 0);
	source.KeyDown(F2, 9500);
	CHECK("a key that casts at once needs no select", source.Cast(false, 9500) == Source::Key && source.key == F2);
	CastSource wheel;
	wheel.KeyDown(F2, 100);
	CHECK("a key pressed earlier does not explain a wheel cast", wheel.Cast(false, 200) == Source::None && wheel.key == 0);
	static_assert(HostSilenceFrames == 25 && SpinGapFrames == 5);

	HostSpin told;
	told.Start(&unit, 100);
	told.Release();
	CHECK("a release ends the spin at once", told.watched && !told.Held(100));
	told.Aim(101);
	CHECK("a hold that comes back before the end goes on", told.watched && told.Held(101));
	told.Release();
	told.Start(&unit, 110);
	CHECK("a release is not carried to the next spin", told.Held(110) && !told.watched);

	// BRODIABLO/Diablo#1887: a slow host may read the release before it has started the spin
	HostSpin quick;
	quick.Mark(&unit, 100, false);
	quick.ReleaseEarly(&unit);
	CHECK("a release before the spin waits with its mark", !quick.Continues(&unit, 101));
	quick.Start(&unit, 105);
	CHECK("and ends that spin at once", quick.watched && !quick.Held(105));
	quick.Start(&unit, 120);
	CHECK("and only that one", quick.Held(120) && !quick.watched);
	quick.Mark(&unit, 200, false);
	quick.ReleaseEarly(&unit);
	quick.Mark(&unit, 205, false);
	quick.Start(&unit, 206);
	CHECK("the next cast's mark forgets it", quick.watched && quick.Held(206));
	quick.Mark(&unit, 300, false);
	quick.ReleaseEarly(&unit);
	quick.Start(&unit, 301 + MarkFrames);
	CHECK("it expires with its mark", quick.Held(301 + MarkFrames) && !quick.watched);
	quick.Mark(&unit, 400, false);
	quick.ReleaseEarly(&other);
	quick.Start(&unit, 401);
	CHECK("another player's release is not taken", quick.watched && quick.Held(401));
	HostSpin none;
	none.ReleaseEarly(&unit);
	none.Start(&unit, 500);
	CHECK("a release with no mark ends nothing", none.Held(500));
	CHECK("no aim is the release", Sendable(ReleasedMark) && !HostAccepts(from, ReleasedMark) && !(ReleasedMark == WatchedMark));

	Hold hold;
	hold.Seen(1000);
	hold.Update();
	CHECK("one long frame does not release", !hold.Lapsed(1500));
	hold.Update();
	CHECK("a second update without the button does", hold.Lapsed(1500));
	CHECK("not before the grace", !hold.Lapsed(1000 + HoldGraceMs));
	hold.Seen(1500);
	CHECK("a report starts it again", !hold.Lapsed(1700) && hold.updates == 0);

	// BRODIABLO/Diablo#1907: the item that gives Whirlwind may be taken off during a held spin
	const uint32_t running = FlagActive, finishing = FlagActive | FlagFinishing, idle = 0;
	CHECK("a skill that disappears during a held spin is left alone", AfterSpin(true, nullptr) == Leftover::Gone);
	CHECK("a skill the host ended is finished", AfterSpin(true, &running) == Leftover::Finish && AfterSpin(true, &finishing) == Leftover::Finish);
	CHECK("another item's idle Whirlwind is not", AfterSpin(true, &idle) == Leftover::Nothing);
	CHECK("a spin nobody steered is the game's", AfterSpin(false, &running) == Leftover::Nothing && AfterSpin(false, nullptr) == Leftover::Nothing);

	using namespace pd2r::whirlwind_watch;
	Inbox inbox;
	Turn turn;
	CHECK("no turn, nothing to draw", !inbox.Take(turn));
	inbox.Put({.unit = 1, .x = 10, .y = 10});
	inbox.Put({.unit = 2, .x = 20, .y = 20});
	inbox.Put({.unit = 1, .x = 11, .y = 11, .ended = 1});
	CHECK("each player's latest turn is drawn once",
	      inbox.Take(turn) && (turn == Turn {2, 20, 20, 0}) && inbox.Take(turn) && (turn == Turn {1, 11, 11, 1}) && !inbox.Take(turn));
	for (uint32_t i = 1; i <= MaxPlayers + 1; ++i) {
		inbox.Put({.unit = i});
	}
	CHECK("a ninth player is dropped", inbox.count == MaxPlayers);

	Peers peers;
	peers.Join(0);
	peers.Join(7);
	peers.Join(7);
	peers.Join(8);
	CHECK("a client is told once however often it says hello", peers.peers[0] == 7 && peers.peers[1] == 8 && peers.peers[2] == 0);
	peers.Leave(7);
	peers.Join(8);
	CHECK("a client that left keeps no second place", peers.peers[0] == 0 && peers.peers[1] == 8);

	WatchList watched;
	CHECK("a spin without turns is the game's", !watched.Held(1, 1000) && !watched.Held(0, 1000));
	watched.Turned({.unit = 1, .x = 5, .y = 5}, 1000);
	CHECK("a turn holds the spin", watched.Held(1, 1000 + WatchGraceMs) && !watched.Held(2, 1000));
	CHECK("a host that went quiet does not", !watched.Held(1, 1001 + WatchGraceMs));
	CHECK("0.9 s without an aim keeps the drawn spin", watched.Held(1, 1000 + 900));
	static_assert(WatchGraceMs > HostSilenceFrames * 40 && WatchForgetMs > WatchGraceMs);  // 40 ms a frame
	watched.Turned({.unit = 1, .x = 6, .y = 5}, 1900);
	CHECK("and the next turn holds it again", watched.Held(1, 1900 + 900));
	watched.Turned({.unit = 1, .x = 5, .y = 5, .ended = 1}, 1100);
	CHECK("the end releases it", !watched.Held(1, 1100));
	watched.Turned({.unit = 1, .x = 5, .y = 5}, 1200);
	CHECK("the next spin is held again", watched.Held(1, 1200));
	watched.Forget(1200 + WatchForgetMs + 1);
	CHECK("an old spin is forgotten", watched.spins[0].unit == 0);
	return g_fail == 0 ? 0 : 1;
}
