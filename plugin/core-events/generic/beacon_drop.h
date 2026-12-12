// pd2rX: the Beacon of Hope's Hell Baal drop (generic/beacon_drop.cpp, BRODIABLO/Diablo#913).
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>

#include <cstddef>

// Registers the monster-death listener; `report` gets one entry. Returns 1 when it is on.
auto InstallBeaconDrop(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
// Live counters for the status command: Hell Baal kills seen and Beacons dropped.
auto BeaconDropCounters(char* out, size_t size) noexcept -> void;
