// core-ui: map notes (BRODIABLO/Diablo#1798): the data of the "at Level" line and the map without it. The calculation
// is in map_value.h. No engine or Windows types (host check plugin/tests/map_notes_wiring_check.cpp).
#pragma once

#include "map_value.h"

#include <algorithm>
#include <iterator>

namespace pd2rx::item_notes::maps {

// itemstatcost.txt row of item_addexperience, the character's own +% experience
inline constexpr int AddExperienceStat = 85;

// Each T1-T3 map's plain clear, as the mean of its layouts: monsters, path tiles, champions, uniques and uniques' minions.
// From the table of docs/features/map-clear-sizes.md, which the host check compares. The line's average needs every one.
inline const ClearTable MapClears = {
    {"m01", {887, 703, 23, 31, 141}}, {"m02", {1289, 817, 25, 33, 148}}, {"m03", {1246, 952, 25, 34, 152}},
    {"m04", {1281, 1240, 26, 35, 154}}, {"m05", {1452, 962, 25, 33, 148}}, {"m06", {1612, 1133, 26, 34, 154}},
    {"m07", {1081, 952, 29, 34, 154}}, {"m08", {1329, 1036, 26, 35, 162}}, {"m09", {1180, 1165, 26, 34, 154}},
    {"m10", {1133, 901, 24, 32, 142}}, {"m11", {1145, 1052, 26, 34, 154}}, {"m12", {1674, 1027, 25, 31, 133}},
    {"m13", {1416, 1062, 26, 35, 160}}, {"m14", {1070, 900, 25, 33, 149}}, {"m15", {820, 755, 22, 30, 140}},
    {"m16", {1095, 904, 25, 33, 150}}, {"m17", {996, 887, 24, 33, 148}}, {"m18", {1178, 789, 24, 32, 145}},
    {"m19", {1071, 972, 24, 32, 146}}, {"m20", {1042, 1180, 28, 33, 149}}, {"m21", {977, 808, 26, 34, 154}},
    {"m22", {1069, 1009, 28, 33, 149}}, {"m23", {1306, 798, 26, 34, 154}}, {"m24", {941, 837, 23, 31, 142}},
    {"m25", {1404, 1251, 26, 34, 154}}, {"m26", {1152, 851, 24, 32, 145}}, {"m27", {1059, 925, 25, 33, 148}},
    {"m28", {1678, 1088, 26, 34, 154}}, {"m29", {1187, 885, 26, 34, 154}}};

// The T1-T3 maps without the line: at character level 90 their plain value is more than 20% from that of Erazure's loot
// filter and their full test clear did not bear ours out (map-notes.md, "Which maps show it").
inline constexpr std::string_view NoLevelLineMaps[] = {"m26"};

// "~1.2x at Level 98"; nothing on a map without clear data, or for a character outside level 80 to 98
inline auto LevelNote(const MapTables& tables, std::string_view code, const Rolls& r, const Viewer& v)
    -> std::optional<std::string> {
	if (std::find(std::begin(NoLevelLineMaps), std::end(NoLevelLineMaps), code) != std::end(NoLevelLineMaps)) {
		return std::nullopt;
	}
	const auto value = LevelValue(tables, MapClears, code, r, v);
	return value ? std::optional(LevelLine(*value, v.level)) : std::nullopt;
}

}  // namespace pd2rx::item_notes::maps
