// core-rules: the pd2rX splash ladder (BRODIABLO/Diablo#1357, #1358): a character's saved splash tier, T0 to T9,
// decides melee splash's damage and base radius. No engine types, so a host check covers it (plugin/tests/splash_ladder_check.cpp) and the
// Corpsefire unlock, the cube upgrades and the panel lines (#1359 to #1362) call the same table.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace pd2rx::splash {

// itemstatcost row `splash_tier` (pinned in pd2rx/identities.toml): saved with the character, CSvBits 4. Debug path:
// `cheat stat splash_tier,<n>` sets it; `core-rules splash trace on` logs each splash's tier, damage % and radius.
inline constexpr int32_t TierStat = 672;
inline constexpr int32_t MinTier = 0, MaxTier = 9;

struct Tier {
	int32_t damagePercent;  // splashed units take this % of the splash hit; the struck unit is untouched
	int32_t baseRadius;     // in the area search's unit (subtiles), before inc_splash_radius
	int32_t level;          // character level a player needs to reach this tier (T0: none)
};

inline constexpr Tier Tiers[MaxTier + 1] = {
	{20, 1, 0},   {30, 2, 1},   {40, 2, 10},  {50, 2, 20},  {60, 3, 30},
	{70, 3, 40},  {80, 3, 50},  {90, 4, 60},  {100, 4, 75}, {100, 5, 90},
};

// A saved value outside 0..9 (a hand-edited save) reads as the nearest tier.
constexpr auto Clamp(int32_t tier) noexcept -> int32_t {
	return tier < MinTier ? MinTier : tier > MaxTier ? MaxTier : tier;
}

constexpr auto Of(int32_t tier) noexcept -> const Tier& {
	return Tiers[Clamp(tier)];
}

// inc_splash_radius counts +1 radius per 20, per source as melee splash sums it (PD2R's rule, kept).
constexpr auto RadiusBonus(int32_t incSplashRadius) noexcept -> int32_t {
	return incSplashRadius / 20;
}

// Radius caps of a player's summons (BRODIABLO/Diablo#1935): a summon follows its owner's tier up to its cap, so many
// small ones do not grow like one large one. Any class not listed, a hireling included, has none.
inline constexpr int32_t NoCap = INT32_MAX, LargeCap = 5, SmallCap = 3;
inline constexpr int32_t LargeSummons[] = {289, 290, 292, 428};  // monstats: Clay, Blood and Fire Golem, Grizzly
inline constexpr int32_t SmallSummons[] = {363, 420, 421};       // monstats: skeleton, Spirit Wolf, Dire Wolf

constexpr auto SummonCap(int32_t classId, bool revived) noexcept -> int32_t {
	if (revived) {
		return LargeCap;
	}
	for (const int32_t id : LargeSummons) {
		if (classId == id) {
			return LargeCap;
		}
	}
	for (const int32_t id : SmallSummons) {
		if (classId == id) {
			return SmallCap;
		}
	}
	return NoCap;
}

// The tier's base radius, at most `cap`, plus the bonus radius, never below 0.
constexpr auto Radius(int32_t tier, int32_t bonusRadius, int32_t cap = NoCap) noexcept -> int32_t {
	const int32_t base = Of(tier).baseRadius;
	const int32_t radius = (base < cap ? base : cap) + bonusRadius;
	return radius > 0 ? radius : 0;
}

// A splash hit's damage scaled to the tier's percent (64-bit product, as the hit block's fields are 32-bit).
constexpr auto Scaled(int32_t value, int32_t tier) noexcept -> int32_t {
	return static_cast<int32_t>(static_cast<int64_t>(value) * Of(tier).damagePercent / 100);
}

enum class Upgrade {
	Allowed,
	WrongTier,    // the character is not exactly one tier below the target
	LevelTooLow,  // below the target tier's character level
	PastMax,      // the target is not T1..T9
};

// May a character at `current`, of character level `level`, move to `target`? One step at a time, upward only.
constexpr auto CanUpgrade(int32_t current, int32_t level, int32_t target) noexcept -> Upgrade {
	if (target <= MinTier || target > MaxTier) {
		return Upgrade::PastMax;
	}
	if (current != target - 1) {
		return Upgrade::WrongTier;
	}
	if (level < Tiers[target].level) {
		return Upgrade::LevelTooLow;
	}
	return Upgrade::Allowed;
}

// The panel line: `Splash Tier N : X%, radius R`, R the total radius with bonuses. Returns snprintf's count.
inline auto PanelText(int32_t tier, int32_t totalRadius, char* out, size_t size) noexcept -> int {
	const int32_t t = Clamp(tier);
	return std::snprintf(out, size, "Splash Tier %d : %d%%, radius %d", static_cast<int>(t),
	                     static_cast<int>(Tiers[t].damagePercent), static_cast<int>(totalRadius));
}

}  // namespace pd2rx::splash
