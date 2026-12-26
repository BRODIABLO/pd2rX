// Host self-check of plugin/core-rules/skill/whirlwind_follow.h (BRODIABLO/Diablo#1430): where a cursor and a stick aim a
// spin, when a hold lapses, when the cost is due, and that a repeated aim is never the same command twice.
#include "../core-rules/skill/whirlwind_follow.h"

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
	CHECK("a click spins for the grace", spin.Held(100 + HostGraceFrames) && !spin.Held(101 + HostGraceFrames));
	spin.seen = spin.aimed = 104;
	CHECK("an aim renews it", spin.Held(104 + HostGraceFrames) && spin.Continues(&unit, 105) && !spin.Continues(&other, 105));
	CHECK("a gap is a new spin", !spin.Continues(&unit, 105 + HostGraceFrames));
	CHECK("the cast's own cost covers 25 frames", !spin.ChargeDue(124) && spin.ChargeDue(125));
	CHECK("then once per 25 frames", !spin.ChargeDue(126) && !spin.ChargeDue(149) && spin.ChargeDue(150));
	spin.Start(&unit, 0xFFFFFFF0U);
	CHECK("the frame counter may wrap", spin.Held(0xFFFFFFF0U + 3) && !spin.ChargeDue(0xFFFFFFFFU) && spin.ChargeDue(9));

	// A spin nobody watches is the game's: the host may end one by silence only after a mark or an aim
	HostSpin plain;
	plain.Start(&unit, 100);
	CHECK("a spin without a mark is not watched", !plain.watched);
	plain.Mark(&unit, 101, true);
	CHECK("a mark during the spin watches it", plain.watched && plain.Held(105) && !plain.Held(106));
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
	static_assert(HostGraceFrames == 5);

	Hold hold;
	hold.Seen(1000);
	hold.Update();
	CHECK("one long frame does not release", !hold.Lapsed(1500));
	hold.Update();
	CHECK("a second update without the button does", hold.Lapsed(1500));
	CHECK("not before the grace", !hold.Lapsed(1000 + HoldGraceMs));
	hold.Seen(1500);
	CHECK("a report starts it again", !hold.Lapsed(1700) && hold.updates == 0);
	return g_fail == 0 ? 0 : 1;
}
