// Sacrifice's corpse explosion (BRODIABLO/Diablo#1422, #1994, #2043): the damage, overkill and delay are PD2's, and only a
// Sacrifice kill explodes.
#include "../common/sacrifice_blast.h"

#include <cstdio>
#include <cstdlib>

using namespace pd2::sacrifice;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

constexpr int32_t BlessedHammer = 112, HolyFire = 102, Meteor = 56, Zeal = 106;

}  // namespace

int main() {
	Check(Percent(256 * 1000, 5) == 256 * 50 && Percent(1000, 125) == 1250 && Percent(-1000, 5) == -50, "percent truncates");
	Check(Percent(INT32_MAX, 125) == INT32_MAX, "percent stops at the largest value");
	Check(Delay(true, 20 << 8, 256) == 14 && Delay(true, 7 << 8, 256) == 3, "the delay is the death's ticks less 6, at least 3");
	Check(Delay(true, 5 << 8, 256) == 30 && Delay(true, 99 << 8, 256) == 30, "a death under 6 ticks or over 36 waits 30");
	Check(Delay(false, 0, 0) == 3 && Delay(true, 20 << 8, 0) == 3, "no animation waits 3");

	Check(Overkill(4000 << 8, 1500 << 8) == 2500 << 8, "overkill is the damage past the life it met");
	Check(Overkill(1500 << 8, 1500 << 8) == 0 && Overkill(10, 1500 << 8) == 0, "no overkill without damage past the life");
	Check(Overkill(INT32_MAX, -256) == INT32_MAX, "overkill does not wrap");
	OpenHits open;
	open.Keep({7, 4000, 1500});
	for (uint64_t nested = 8; nested < 20; ++nested) {
		open.Keep({nested, 1, 1});
	}
	const Hit* kept = open.Find(7);
	Check(kept != nullptr && kept->total == 4000 && kept->lifeBefore == 1500, "hits inside a hit do not lose its numbers");
	Check(open.Find(0) == nullptr && open.Find(99) == nullptr, "an unknown hit has none");
	// The worked example of docs/features/core-rules/start-functions.md: 2000-3000 life, 4000 damage from 1500 life
	const Damage example = BlastDamage(2000, 3000, 5, Overkill(4000 << 8, 1500 << 8), 125);
	Check(example.base == 125 << 8 && example.extra == 3125 << 8, "5% of the average life and 125% of the overkill");

	Check(Judge({.melee = true, .hitSkill = SkillId, .currentSkill = SkillId}) == Verdict::Explodes, "a Sacrifice strike explodes");
	Check(Judge({.melee = true, .currentSkill = SkillId}) == Verdict::Explodes, "a strike with no skill on the hit explodes");
	Check(Judge({.currentSkill = SkillId}) == Verdict::Explodes, "an explosion's kill chains while Sacrifice is in use");
	Check(Judge({.currentSkill = 0}) == Verdict::NotSacrifice, "an explosion's kill after the swing does not chain");
	Check(Judge({.melee = true, .hitSkill = Zeal, .currentSkill = Zeal}) == Verdict::NotSacrifice, "a Zeal kill does not explode");
	Check(Judge({.hitSkill = HolyFire, .hitSkillIsAura = true, .currentSkill = SkillId}) == Verdict::Explodes,
	      "an aura pulse follows the skill in use");
	Check(Judge({.missile = true, .hitSkill = BlessedHammer, .currentSkill = SkillId, .ownerHasSacrifice = true}) ==
	          Verdict::MissileOfAnotherSkill,
	      "a Blessed Hammer kill during a Sacrifice does not explode");
	Check(Judge({.hitSkill = Meteor, .currentSkill = SkillId}) == Verdict::AreaOfAnotherSkill,
	      "a Meteor landing during a Sacrifice does not explode");
	Check(Judge({.missile = true, .hitSkill = SkillId, .ownerHasSacrifice = true}) == Verdict::Explodes,
	      "a Sacrifice missile of an owner with Sacrifice explodes");
	Check(Judge({.missile = true, .hitSkill = SkillId, .currentSkill = SkillId}) == Verdict::MissileOwnerWithoutSacrifice,
	      "a Sacrifice missile of an owner without it does not explode");

	std::printf("%s\n", g_failures == 0 ? "sacrifice_blast_check: ok" : "sacrifice_blast_check: FAILED");
	return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
