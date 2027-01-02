// core-events: Kadala's Heirloom, one per character (generic/heirloom_carry.cpp, BRODIABLO/Diablo#2188).
#pragma once

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

// uniqueitems.txt row "Nethercrow" (*ID), the row a Kadala's Heirloom records as its unique
inline constexpr int32_t HeirloomUniqueId = 352;

// Adds the pickup rule; `report` gets one entry. Returns 1 when it is on.
auto InstallHeirloomCarry(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
// Live counters for the core-events status command: pickups refused and allowed, and the last judgement
auto HeirloomCarryCounters(char* out, size_t size) noexcept -> void;
