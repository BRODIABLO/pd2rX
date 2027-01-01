// core-rules: a skill gets no cooldown in town, as in PD2 (BRODIABLO/Diablo#2184): the rule, without engine types, so
// tests/town_cooldown_check.cpp builds it on the host.
#pragma once

#include <cstdint>

namespace pd2::town_cooldown {

// The skills PD2's usable test (ProjectDiablo.dll `0x102fc290`) keeps on cooldown in town. PD2's Vampire Form is row 388.
constexpr uint32_t Werewolf = 223, Werebear = 228, VampireForm = 460;

constexpr auto KeepsCooldown(uint32_t skillId) noexcept -> bool {
	return skillId == Werewolf || skillId == Werebear || skillId == VampireForm;
}

// The frames the game may set for the skill, from the `frames` it is about to set
constexpr auto Frames(uint32_t skillId, bool inTown, int32_t frames) noexcept -> int32_t {
	return inTown && !KeepsCooldown(skillId) ? 0 : frames;
}

}  // namespace pd2::town_cooldown
