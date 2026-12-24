// Native PD2 maps (#2353): what the native map parts share (docs/research/pd2-native-maps/phase0-runtime.md, section 3).
// Laid by B0 (#2359) and frozen: a change here is a checkpoint PR. Each declaration names the lane file that defines it.
// Cartographer is retired (#2367): the native parts always install; test_hook_owners.py holds the one-owner-per-site table.
#pragma once

#include "../open_gate.h"  // OpenKey: the shared 'MAPS' counter (one map per game)
#include "pd2_engine.h"

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>

namespace native_map {

using d2r::Game;

// --- Signatures (B0) -------------------------------------------------------------------------------------------------
// Toolkit entries (d2r::sig, resolved by d2r::Bind): ItemSpellCheck, ItemSpellUse (the dispatchers B1 hooks),
// OpenRedPortal and GameCounter (B1 calls them).

// --- Levels (section 3, ID allocations) ------------------------------------------------------------------------------

inline constexpr int32_t FirstLevel = 171;  // Ruined Cistern (PD2 174)
inline constexpr int32_t LastLevel = 223;   // 172-223: the other 52 PD2 map levels in PD2 Id order
inline constexpr int32_t LevelCap = 255;    // SetPortalDest takes the level as a byte: no level above this
constexpr auto IsNativeMapLevel(int32_t level) noexcept -> bool {
	return level >= FirstLevel && level <= LastLevel;
}

inline constexpr int32_t MapItemSpell = 16;  // misc `spelldesc`/spell 16 opens a map; spell 19 slot 0 is the uber keys'

// --- Stats (section 3, stat contract) --------------------------------------------------------------------------------

inline constexpr int32_t Pd2MapStatFirst = 371;  // PD2's map_* stats at their port ids (PD2 id + 53): the Routes table
inline constexpr int32_t Pd2MapStatLast = 561;
inline constexpr int32_t CorruptedStat = 413;    // item-only, never routed
inline constexpr int32_t CorruptorStat = 414;    // item-only, never routed
inline constexpr int32_t MapForceEventStat = 553;  // the catalyst marker: map_events.cpp layer 1 only, never a buff
inline constexpr int32_t CartoStatFirst = 564;   // Cartographer's map stats on saved items, routed by translation
inline constexpr int32_t CartoStatLast = 651;
inline constexpr int32_t CartoMapLevelStat = 564;  // cartographer_map_level: sets the area level
inline constexpr int32_t ItemQuantityStat = 652;   // core-events, unchanged
inline constexpr int32_t CartoFixedLayoutStat = 653;  // inert, row kept
inline constexpr int32_t MapState = 244;  // state `map`: the map stat list's state

// --- Game counter keys (D2R's per-game counters, d2r::sig::GameCounter) ----------------------------------------------
// Map context is per game, never per process (finding 4). 'MAPS' is open_gate.h's OpenKey (one map per game);
// new keys spell NM + two letters and are listed only here.

inline constexpr uint32_t LevelKey = 0x4e4d4c56;  // 'NMLV': the open map's level, 0 for none
inline constexpr uint32_t TierKey = 0x4e4d5452;   // 'NMTR': the open map's tier (1-5, PD2 s14)
inline constexpr uint32_t OwnerKey = 0x4e4d4f57;  // 'NMOW': unit id of the player who opened it

// --- Map context (defined by their lanes) ----------------------------------------------------------------------------

auto NativeMapOpen(Game* game) noexcept -> bool;       // native_open.cpp (B1): a native map is open in this game
auto NativeMapLevel(Game* game) noexcept -> int32_t;   // native_open.cpp (B1): its level, 0 for none
auto NativeMapTier(int32_t level) noexcept -> int32_t; // native_open.cpp (B1): a native map level's tier, 0 for none
void ApplyMapArea(Game* game, int32_t level) noexcept; // native_area.cpp (B3): the map's area stats on that level

}  // namespace native_map
