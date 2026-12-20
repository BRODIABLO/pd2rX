#pragma once

#include "sig.h"

#include <D2RLPlugin/api.h>
#include <cstddef>

namespace stat_point_buttons {
extern sigscan::Entry* const Uses[3];
void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;
}  // namespace stat_point_buttons
