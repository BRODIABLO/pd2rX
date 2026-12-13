// pd2rX: the Beacon of Hope's Hell Baal drop (ubers/beacon_drop.cpp, BRODIABLO/Diablo#913).
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>

#include <cstddef>

// Registers the monster-death listener; `report` gets one entry. Returns 1 when it is on.
auto InstallBeaconDrop(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
// Live counters for the core-events status command: kills judged, drops, no-drops, unread players, pickups refused and
// allowed, and the last verdict with its per-source Beacon counts (the game check reads them; no event logs).
auto BeaconDropCounters(char* out, size_t size) noexcept -> void;
