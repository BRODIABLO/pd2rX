// PD2's map cube op: cubemain op 30 blocks the transmute (cube_ops.cpp).
#pragma once

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

// Installs the op 30 hook; `report` gets one entry. Returns how many rules were installed.
auto InstallCubeOps(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
auto CubeOpCount() noexcept -> int;
// Live counters for the status command.
auto CubeOpCounters(char* out, size_t size) noexcept -> void;

// pd2rX's Soul tier gate (BRODIABLO/Diablo#917, Vincent's decision of 2026-12-14), with no engine types so the host check
// builds it. A Soul line is ten tier skills with consecutive pinned ids (pd2rx/identities.toml); the Beacon of Hope
// grants the current tier as an `oskill` (item_nonclassskill, layer = the skill id). A Soul recipe is a cubemain row whose
// first output mod grants +1 to a tier skill and whose second, on an upgrade, takes -1 from the tier below (the additive
// cube mods the Soul Point deposit uses). The gate lets it run only when the Beacon holds exactly the tier below the one
// it grants: a second unlock, a wrong-tier upgrade and any upgrade past Tier 10 are refused, and the -1 always lands on a
// +1, so no negative skill line is left.
namespace pd2rx::soul {

inline constexpr int Tiers = 10;
inline constexpr int32_t StatOskill = 97;           // itemstatcost item_nonclassskill
inline constexpr uint32_t BeaconCode = 0x20686f62;  // 'boh ' as ItemCode returns it (common/beacon.h Code)
inline constexpr int32_t Lines[] = {701, 712};      // each line's Tier 1 skill: AmaSummon, SorSummon

// The line's Tier 1 skill id when `skill` is a tier skill, else 0
constexpr auto LineOf(int32_t skill) noexcept -> int32_t {
	for (const int32_t first : Lines) {
		if (skill >= first && skill < first + Tiers) {
			return first;
		}
	}
	return 0;
}

// The Beacon's tier in the line that starts at `first`: 0 when it holds none, 1-10 for the one tier it holds, -1 when it
// holds more than one (never made by the recipes; refused rather than guessed). `level(skill)` is the oskill's value.
template <typename Level>
constexpr auto BeaconTier(int32_t first, Level level) noexcept -> int {
	int tier = 0;
	for (int t = 1; t <= Tiers; ++t) {
		if (level(first + t - 1) > 0) {
			if (tier != 0) {
				return -1;
			}
			tier = t;
		}
	}
	return tier;
}

// A recipe granting tier skill `grants` runs only on a Beacon at the tier just below it
template <typename Level>
constexpr auto Allows(int32_t grants, Level level) noexcept -> bool {
	const int32_t first = LineOf(grants);
	const int held = first != 0 ? BeaconTier(first, level) : -1;
	return first != 0 && held >= 0 && held == grants - first;
}

}  // namespace pd2rx::soul
