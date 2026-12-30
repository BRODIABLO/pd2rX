// core-ui: map notes (BRODIABLO/Diablo#1798): the data of the "at Level" line and the maps that show it. The calculation
// is in map_value.h. No engine or Windows types (host check plugin/tests/map_notes_wiring_check.cpp).
#pragma once

#include "map_value.h"

#include <algorithm>
#include <iterator>

namespace pd2rx::item_notes::maps {

// itemstatcost.txt row of item_addexperience, the character's own +% experience
inline constexpr int AddExperienceStat = 85;

// The mean monsters and path tiles of each T1-T3 map: the table of docs/features/map-clear-sizes.md, which the host check
// compares. The line's average needs every one of them.
inline const ClearTable MapClears = {
    {"m01", {887, 703}},   {"m02", {1289, 817}},  {"m03", {1246, 952}},  {"m04", {1281, 1240}}, {"m05", {1452, 962}},
    {"m06", {1612, 1133}}, {"m07", {1081, 952}},  {"m08", {1614, 1036}}, {"m09", {1180, 1165}}, {"m10", {1133, 901}},
    {"m11", {1145, 1052}}, {"m12", {1674, 1027}}, {"m13", {1414, 1062}}, {"m14", {1070, 900}},  {"m15", {818, 755}},
    {"m16", {1095, 904}},  {"m17", {994, 887}},   {"m18", {1178, 789}},  {"m19", {1071, 972}},  {"m20", {1042, 1180}},
    {"m21", {977, 808}},   {"m22", {1069, 1009}}, {"m23", {1306, 798}},  {"m24", {939, 837}},   {"m25", {1404, 1251}},
    {"m26", {1152, 851}},  {"m27", {1059, 925}},  {"m28", {1678, 1088}}, {"m29", {1187, 885}}};

// The maps that show the line: the T1-T3 maps with a 15% expected error (map-clear-sizes.md, "Expected error"). m04, m13,
// m14, m17, m18 and m27 wait for one full test clear each; a map is added here when its estimate holds.
inline constexpr std::string_view LevelLineMaps[] = {
    "m01", "m02", "m03", "m05", "m06", "m07", "m08", "m09", "m10", "m11", "m12", "m15",
    "m16", "m19", "m20", "m21", "m22", "m23", "m24", "m25", "m26", "m28", "m29"};

// "~1.2x at Level 98"; nothing on another map, or for a character outside level 80 to 98
inline auto LevelNote(const MapTables& tables, std::string_view code, const Rolls& r, const Viewer& v)
    -> std::optional<std::string> {
	if (std::find(std::begin(LevelLineMaps), std::end(LevelLineMaps), code) == std::end(LevelLineMaps)) {
		return std::nullopt;
	}
	const auto value = LevelValue(tables, MapClears, code, r, v);
	return value ? std::optional(LevelLine(*value, v.level)) : std::nullopt;
}

}  // namespace pd2rx::item_notes::maps
