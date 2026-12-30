// PD2's item generation and loot rules (IR8, #243), loot_rules.cpp.
#pragma once

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

// Installs the item generation rules; `report` gets one entry per rule. Returns how many were installed.
auto InstallLootRules(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
auto LootRuleCount() noexcept -> int;
// Live counters for the status command.
auto LootRuleCounters(char* out, size_t size) noexcept -> void;
// `core-rules armageddon` (dev): queues the swap of the first Phase Blade in the local player's inventory for the
// Armageddon Blade; `why` gets the console answer. False when it could not be queued.
auto QueueArmageddon(char* why, size_t whySize) noexcept -> bool;

// True while Chaos Sanctuary's seal sweep (0x5e5990) kills its monsters, from the seal quest's data. The sweep sets +0x33
// at its start and each of its callers sets +0x21 right after it returns; +0x31 is set once Diablo is out, which also
// clears +0x21.
constexpr auto SealSweepRuns(const uint8_t* quest) noexcept -> bool {
	return quest != nullptr && quest[0x33] != 0 && quest[0x21] == 0 && quest[0x31] == 0;
}
