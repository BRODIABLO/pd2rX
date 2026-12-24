// core-ui: the splash ladder's panel line, `Splash Tier N : X%, radius R` (BRODIABLO/Diablo#1361). Write() fills a
// named text widget of any panel layout, so another panel (the mercenary's) only picks the two units.
#pragma once

#include "sig.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/handles.h>
#include <D2RLPlugin/widgets.h>

#include <cstddef>

namespace splash_line {

// UI thread. While `panel` is open and visible, puts the line in its text widget `widget`: `tierOwner` (the player)
// holds the tier, `splasher` (the player or the mercenary) the radius bonuses.
void Write(const D2RL::PluginContext* context, const D2RL::WidgetService* widgets, const char* panel,
           const char* widget, D2RL::UnitHandle tierOwner, D2RL::UnitHandle splasher) noexcept;

extern sigscan::Entry* const Uses[1];
void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

}  // namespace splash_line
