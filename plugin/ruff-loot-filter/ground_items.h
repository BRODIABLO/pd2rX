#pragma once
// The question every scan for items asks the PluginSDK.

#include <D2RLPlugin/units.h>

namespace RuffLootFilter {

// Every item. `classId` must be set: 0 is no "any" but the first item row, the Hand Axe.
[[nodiscard]] constexpr D2RL::Units::UnitQuery AllItems() noexcept {
    return {.structSize = D2RL::Units::UnitQuerySize,
            .flags = 0,
            .kindMask = D2RL::Units::KindItem,
            .classId = D2RL::Units::InvalidUnitId,
            .owner = D2RL::InvalidUnitHandle,
            .center = D2RL::InvalidUnitHandle};
}

} // namespace RuffLootFilter
