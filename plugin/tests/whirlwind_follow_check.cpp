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
	static_assert(HostGraceFrames == 5);
	return g_fail == 0 ? 0 : 1;
}
