#pragma once
// The SDK layer for a check that compiles one rule on its own and never installs it (BRODIABLO/Diablo#1578).
#include "../core-rules/sdk_functions/sdk_functions.h"

namespace sdk_functions {
auto SlotFunction(const sigscan::Entry&, int) noexcept -> uint64_t { return 0; }
auto Replace(const sigscan::Entry&, int, uint64_t, const void*) noexcept -> bool { return false; }
inline const D2RL::GameFunctions::MissileCall* g_hostMissileHit = nullptr;
auto HostMissileHitCall() noexcept -> const D2RL::GameFunctions::MissileCall* { return g_hostMissileHit; }
} // namespace sdk_functions
