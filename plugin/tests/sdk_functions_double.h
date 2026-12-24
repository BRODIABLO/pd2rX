#pragma once
// The SDK layer for a check that compiles one rule on its own and never installs it (BRODIABLO/Diablo#1578).
#include "../core-rules/sdk_functions/sdk_functions.h"

namespace sdk_functions {
auto SlotFunction(uint64_t, int) noexcept -> uint64_t { return 0; }
auto Replace(uint64_t, int, uint64_t, const void*) noexcept -> bool { return false; }
} // namespace sdk_functions
