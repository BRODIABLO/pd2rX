// Host self-check of core-rules/skill/revive_overhaul.h (BRODIABLO/Diablo#849).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target revive_overhaul_check
#include "skill/revive_overhaul.h"

#include <cstdint>
#include <cstdio>

// The header's two engine calls live in the rule; the host check never calls them.
namespace pd2rx::revive {
auto CaptureAura(void*) noexcept -> AuraSnapshot {
	return {};
}
void RestoreAura(void*, const AuraSnapshot&) noexcept {}
}  // namespace pd2rx::revive

int main() {
	using namespace pd2rx::revive;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	const Policy none = SelectPolicy(false, false), idle = SelectPolicy(true, false), fighting = SelectPolicy(true, true);
	check("a monster that is not a revive keeps D2R's step", !none.noScatter && !none.follow && !SelectPolicy(false, true).follow);
	check("a revive never scatters, target or not", idle.noScatter && fighting.noScatter);
	check("only a revive with no target gets the tighter follow", idle.follow && !fighting.follow);

	check("D2R's distances pass for another monster",
	      LeashDistance(0, none) == 0 && LeashDistance(1, none) == 1 && LeashDistance(12, none) == 12 && LeashDistance(25, none) == 25);
	check("the scatter branch (within 1) is skipped for a revive", LeashDistance(0, idle) == 2 && LeashDistance(1, fighting) == 2);
	check("the skip stays under the catch-up", LeashDistance(1, idle) <= NativeCatchUpDistance);
	check("an idle revive catches up past 8, not 20",
	      LeashDistance(8, idle) == 8 && LeashDistance(9, idle) == 21 && LeashDistance(20, idle) == 21);
	check("past 20 D2R already catches up", LeashDistance(21, idle) == 21 && LeashDistance(40, idle) == 40);
	check("a fighting revive keeps D2R's catch-up", LeashDistance(12, fighting) == 12 && LeashDistance(2, fighting) == 2);
	check("a failed distance (-1) passes", LeashDistance(-1, idle) == -1);
	check("an idle revive walks to within 4 with bonus 80", WalkDistance(19, idle) == 4 && CatchUpBonus(40, idle) == 80);
	check("others keep D2R's walk and bonus", WalkDistance(19, fighting) == 19 && CatchUpBonus(40, none) == 40);

	check("corpsesel and revive both needed", MonStats2AllowsRevive(0x80, 0x02) && MonStats2AllowsRevive(0xff, 0xff) &&
	                                              !MonStats2AllowsRevive(0x7f, 0x02) && !MonStats2AllowsRevive(0x80, 0xfd));
	check("attackable without revive is refused (sandleaper: corpsesel, isatt, no revive)",
	      !MonStats2AllowsRevive(0x80, 0x01) && MonStats2AllowsRevive(0x80, 0x03));
	check("elite mask is champion, unique, superunique", EliteMask == (2 | 4 | 8));
	const SwitchAiChecks normal = ReviveSwitchAiChecks(false, false), elite = ReviveSwitchAiChecks(true, false),
	                     superUnique = ReviveSwitchAiChecks(true, true);
	check("a normal monster keeps every switch-AI check", normal.unique && normal.switchAi);
	check("an elite drops only the unique check", !elite.unique && elite.switchAi);
	check("a superunique also drops the switchai check (Lord De Seis)", !superUnique.unique && !superUnique.switchAi);
	check("the superunique flag needs the elite route", ReviveSwitchAiChecks(false, true).unique && ReviveSwitchAiChecks(false, true).switchAi);
	check("the superunique flag is inside the elite mask", SuperUniqueFlag == 2 && (EliteMask & SuperUniqueFlag) == SuperUniqueFlag);
	check("D2R's Revive route is recognized", SameRoute(Route {3, 21, 58, 24, 0}, NativeRoute));
	check("the elite route keeps PD2R's srvdo 58", EliteRoute.srvDo == 58 && SameRoute(Route {2, 0, 58, 39, 36}, EliteRoute));
	check("another route is neither", !SameRoute(Route {3, 21, 57, 24, 0}, NativeRoute) && !SameRoute(Route {3, 21, 57, 24, 0}, EliteRoute));

	// A guest's record line (BRODIABLO/Diablo#1336)
	{
		using persist::Kept;
		const RaiseFacts zombie {.known = true, .monFlags = MonSwitchAi | 0x800, .stats2Flags4 = CorpseSelBit, .stats2Flags5 = ReviveBit,
		                         .modes = ModeWalkBit, .superUniqueClass = 58, .umodRows = 45, .levelRows = 111};
		const auto with = [&](auto change) {
			RaiseFacts facts = zombie;
			change(facts);
			return facts;
		};
		const auto refused = [](const Kept& kept, const RaiseFacts& facts) { return WhyNotRaisable(kept, facts) != nullptr; };
		const Kept plain {5, 85};
		check("a plain revive is raised", !refused(plain, zombie));
		check("no such class", refused(plain, with([](RaiseFacts& f) { f.known = false; })));
		check("no corpse to select", refused(plain, with([](RaiseFacts& f) { f.stats2Flags4 = 0; })));
		check("Revive refuses the class", refused(plain, with([](RaiseFacts& f) { f.stats2Flags5 = 0; })));
		check("a class that cannot walk", refused(plain, with([](RaiseFacts& f) { f.modes = 0xfb; })));
		check("a boss", refused(plain, with([](RaiseFacts& f) { f.monFlags |= MonBoss; })));
		check("a prime evil", refused(plain, with([](RaiseFacts& f) { f.monFlags |= MonPrimeEvil; })));
		const RaiseFacts seis = with([](RaiseFacts& f) { f.monFlags = 0; });
		check("a class without switchai", refused(plain, seis));
		check("but as its superunique it is raised", !refused({58, 85, {0x000a, 1, 37, {5}}}, seis));
		check("another class under that name is not", refused({59, 85, {0x000a, 1, 37, {5}}}, seis));
		check("nor as a plain unique", refused({58, 85, {0x0008, 1, 37, {5}}}, seis));
		check("the highest monlvl row and one more", !refused({5, 110}, zombie) && refused({5, 111}, zombie) && refused({5, 0}, zombie));
		check("umods end with monumod", !refused({5, 85, {8, 1, 0, {44, 21}}}, zombie) && refused({5, 85, {8, 1, 0, {5, 45}}}, zombie));
		check("a boss aura", !refused({5, 85, {8, 1, 0, {30}, 542, 12}}, zombie) && !refused({5, 85, {8, 1, 0, {30}, 123, 20}}, zombie));
		check("a skill no elite runs as its aura", refused({5, 85, {8, 1, 0, {30}, 95, 12}}, zombie));
		check("an aura level no elite has", refused({5, 85, {8, 1, 0, {30}, 542, 99}}, zombie));
	}

	const uint8_t aura[] = {5, 30, 0, 0, 0, 0, 0, 0, 0};
	const uint8_t noAura[] = {5, 7, 0, 30, 0, 0, 0, 0, 0};  // 30 after the terminator does not count
	const uint8_t full[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
	check("Aura Enchanted is found in the umod list", HasAuraEnchanted(aura));
	check("the list ends at its first 0", !HasAuraEnchanted(noAura) && !HasAuraEnchanted(full) && !HasAuraEnchanted(nullptr));

	const AuraSnapshot held {103, 7};
	check("nothing captured: nothing done", ChooseAuraAction(AuraSnapshot {}, true, 103, 7) == AuraAction::None);
	check("an empty right slot gets the aura back", ChooseAuraAction(held, false, 0, -1) == AuraAction::Restore);
	check("the same aura is started again", ChooseAuraAction(held, true, 103, 7) == AuraAction::Restore);
	check("another skill or owner is not overwritten",
	      ChooseAuraAction(held, true, 0, 7) == AuraAction::Conflict && ChooseAuraAction(held, true, 103, 8) == AuraAction::Conflict);

	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
