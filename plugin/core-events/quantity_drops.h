// Item Quantity (#1596): extra rolls of a dead monster's own TC from its killer's item_quantity stat (quantity_drops.cpp).
#pragma once

#include "death_steps.h"

#include <D2RLPlugin/api.h>

#include <cstddef>

// Registers the treasure roll listener the extra rolls read; false when the loader lacks the WorldService or UnitService
// calls, and then a kill gets no extra roll.
auto InstallQuantityDrops(const D2RL::PluginContext* context) noexcept -> bool;
// Called by key_drops' monster-death listener after the uber steps.
auto QuantityDrops(const DeathContext& death) noexcept -> void;
// Shared quantity and native map drop source. No treasure or no player owner means no extra rolls.
auto KillerPlayer(const DeathContext& death) noexcept -> d2r::Unit*;
// Live counters for the status command.
auto QuantityDropsCounters(char* out, size_t size) noexcept -> void;
