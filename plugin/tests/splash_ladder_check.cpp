// Host self-check of plugin/common/splash_ladder.h: the pd2rX splash ladder (BRODIABLO/Diablo#1358).
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target splash_ladder_check
#include "splash_ladder.h"

#include <cstdio>
#include <cstring>

namespace sl = pd2rx::splash;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

namespace {

struct Row {
	int32_t damage, radius, level;
};

// The table of BRODIABLO/Diablo#1357, written out again so a typo in the header fails here.
constexpr Row Expected[] = {
	{20, 1, 0}, {30, 2, 1}, {40, 2, 10}, {50, 2, 20}, {60, 3, 30},
	{70, 3, 40}, {80, 3, 50}, {90, 4, 60}, {100, 4, 75}, {100, 5, 90},
};

// The summons of BRODIABLO/Diablo#1935, by monstats row, with the radius of each tier written out: capped at 5, capped
// at 3, no cap.
constexpr int32_t Large[] = {289, 290, 292, 428};               // Clay, Blood and Fire Golem, Grizzly
constexpr int32_t Small[] = {363, 420, 421};                    // skeleton, Spirit Wolf, Dire Wolf
constexpr int32_t Uncapped[] = {357, 417, 418, 291, 338};       // Valkyrie, Shadows, any other: Iron Golem, a hireling
constexpr int32_t SmallRadius[] = {1, 2, 2, 2, 3, 3, 3, 3, 3, 3};

auto Panel(int32_t tier, int32_t radius) -> const char* {
	static char text[64];
	sl::PanelText(tier, radius, text, sizeof(text));
	return text;
}

}  // namespace

int main() {
	char name[96];
	for (int32_t tier = 0; tier <= 9; ++tier) {
		const auto& row = Expected[tier];
		std::snprintf(name, sizeof(name), "T%d: %d%% damage, base radius %d, level %d", tier, row.damage, row.radius,
		              row.level);
		CHECK(name, sl::Of(tier).damagePercent == row.damage && sl::Of(tier).baseRadius == row.radius &&
		                sl::Of(tier).level == row.level);
		std::snprintf(name, sizeof(name), "T%d radius: base, +1 with +20%% splash radius", tier);
		CHECK(name, sl::Radius(tier, 0) == row.radius && sl::Radius(tier, sl::RadiusBonus(20)) == row.radius + 1);
		std::snprintf(name, sizeof(name), "T%d damage: 1000 splashes as %d", tier, row.damage * 10);
		CHECK(name, sl::Scaled(1000, tier) == row.damage * 10);
	}
	for (int32_t tier = 0; tier <= 9; ++tier) {
		const auto radius = [tier](int32_t classId, bool revived, int32_t bonus) {
			return sl::Radius(tier, bonus, sl::SummonCap(classId, revived));
		};
		bool large = true, small = true, uncapped = true;
		for (const int32_t id : Large) large = large && radius(id, false, 0) == Expected[tier].radius;
		for (const int32_t id : Small) small = small && radius(id, false, 0) == SmallRadius[tier];
		for (const int32_t id : Uncapped) uncapped = uncapped && radius(id, false, 0) == Expected[tier].radius;
		std::snprintf(name, sizeof(name), "T%d: golems and Grizzly splash at radius %d", tier, Expected[tier].radius);
		CHECK(name, large);
		std::snprintf(name, sizeof(name), "T%d: skeletons and wolves splash at radius %d", tier, SmallRadius[tier]);
		CHECK(name, small);
		std::snprintf(name, sizeof(name), "T%d: Valkyries, Shadows and others splash at the tier's radius", tier);
		CHECK(name, uncapped);
		std::snprintf(name, sizeof(name), "T%d: a revived monster splashes at radius %d", tier, Expected[tier].radius);
		CHECK(name, radius(19, true, 0) == Expected[tier].radius);
	}
	CHECK("caps: 5 for golems, Grizzly and Revives, 3 for skeletons and wolves, none for the rest",
	      sl::SummonCap(289, false) == 5 && sl::SummonCap(290, false) == 5 && sl::SummonCap(292, false) == 5 &&
	          sl::SummonCap(428, false) == 5 && sl::SummonCap(19, true) == 5 &&
	          sl::SummonCap(363, false) == 3 && sl::SummonCap(421, false) == 3 && sl::SummonCap(357, false) == sl::NoCap &&
	          sl::SummonCap(417, false) == sl::NoCap && sl::SummonCap(418, false) == sl::NoCap);
	CHECK("a Clay Golem's own +1 goes over its cap", sl::Radius(9, sl::RadiusBonus(20), sl::SummonCap(289, false)) == 6);
	CHECK("a skeleton's own +1 goes over its cap", sl::Radius(9, 1, sl::SummonCap(363, false)) == 4);
	CHECK("a hireling's radius is unchanged", sl::Radius(9, 1, sl::SummonCap(338, false)) == sl::Radius(9, 1));

	CHECK("a saved tier below 0 reads as T0", sl::Of(-1).damagePercent == 20 && sl::Of(-1).baseRadius == 1);
	CHECK("a saved tier above 9 reads as T9", sl::Of(15).damagePercent == 100 && sl::Of(15).baseRadius == 5);
	CHECK("inc_splash_radius counts 1 per 20", sl::RadiusBonus(19) == 0 && sl::RadiusBonus(20) == 1 &&
	                                               sl::RadiusBonus(41) == 2 && sl::RadiusBonus(61) == 3);
	CHECK("the radius never goes below 0", sl::Radius(0, -3) == 0);
	CHECK("damage scaling does not overflow", sl::Scaled(2000000000, 3) == 1000000000);

	for (int32_t target = 1; target <= 9; ++target) {
		const int32_t level = Expected[target].level;
		std::snprintf(name, sizeof(name), "T%d -> T%d allowed at level %d", target - 1, target, level);
		CHECK(name, sl::CanUpgrade(target - 1, level, target) == sl::Upgrade::Allowed);
		std::snprintf(name, sizeof(name), "T%d -> T%d allowed above level %d", target - 1, target, level);
		CHECK(name, sl::CanUpgrade(target - 1, 99, target) == sl::Upgrade::Allowed);
		if (level > 1) {
			std::snprintf(name, sizeof(name), "T%d -> T%d refused at level %d: level too low", target - 1, target,
			              level - 1);
			CHECK(name, sl::CanUpgrade(target - 1, level - 1, target) == sl::Upgrade::LevelTooLow);
		}
		std::snprintf(name, sizeof(name), "T%d -> T%d refused: already there", target, target);
		CHECK(name, sl::CanUpgrade(target, 99, target) == sl::Upgrade::WrongTier);
		if (target >= 2) {
			std::snprintf(name, sizeof(name), "T%d -> T%d refused: a skip", target - 2, target);
			CHECK(name, sl::CanUpgrade(target - 2, 99, target) == sl::Upgrade::WrongTier);
		}
		if (target <= 8) {
			std::snprintf(name, sizeof(name), "T%d -> T%d refused: never down", target + 1, target);
			CHECK(name, sl::CanUpgrade(target + 1, 99, target) == sl::Upgrade::WrongTier);
		}
	}
	CHECK("wrong tier wins over level too low", sl::CanUpgrade(0, 1, 5) == sl::Upgrade::WrongTier);
	CHECK("past T9 refused", sl::CanUpgrade(9, 99, 10) == sl::Upgrade::PastMax);
	CHECK("T0 is no upgrade target", sl::CanUpgrade(0, 99, 0) == sl::Upgrade::PastMax &&
	                                     sl::CanUpgrade(-1, 99, 0) == sl::Upgrade::PastMax);

	CHECK("panel T0", std::strcmp(Panel(0, 1), "Splash Tier 0 : 20%, radius 1") == 0);
	CHECK("panel T3 with +1 radius", std::strcmp(Panel(3, 3), "Splash Tier 3 : 50%, radius 3") == 0);
	CHECK("panel T6", std::strcmp(Panel(6, 3), "Splash Tier 6 : 80%, radius 3") == 0);
	CHECK("panel T9 with +3 radius", std::strcmp(Panel(9, 8), "Splash Tier 9 : 100%, radius 8") == 0);
	char tiny[8];
	CHECK("panel text truncates safely", sl::PanelText(9, 5, tiny, sizeof(tiny)) > 7 && std::strlen(tiny) == 7);

	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
