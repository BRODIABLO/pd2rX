// core-ui: map notes (BRODIABLO/Diablo#1538): the lines a map item gets, and the recolouring of the description line of
// each roll in DangerColours. No engine or Windows types (host check plugin/tests/map_notes_wiring_check.cpp).
//
// A description line is tied to its stat by the strings itemstatcost.txt names for that stat (descstrpos / descstrneg
// and descstr2, or the dgrp strings of a grouped line), read in the game's language: the SDK's single-stat tooltip
// events leave grouped lines out, so the lines are found in the complete item text.
#pragma once

#include "map_boss.h"
#include "map_clears.h"
#include "map_danger.h"
#include "map_value.h"

#include <array>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes::maps {

// The string keys of one description line: both strings are in the line. `second` empty: the line is `first` alone
struct LineKey {
	std::string first, second;
};
// A stat's own line and its grouped line, by the sign of the roll
struct StatKeys {
	LineKey positive, negative, groupPositive, groupNegative;
};
using LineKeys = std::array<StatKeys, MapStats>;

struct MapData {
	MapTables tables;
	LineKeys keys;
};

inline auto ParseLineKeys(std::string_view itemstatcost) -> LineKeys {
	LineKeys out;
	const lines::Table t = lines::ParseTable(itemstatcost);
	const int name = t.Column("Stat"), pos = t.Column("descstrpos"), neg = t.Column("descstrneg"), two = t.Column("descstr2"),
	          groupPos = t.Column("dgrpstrpos"), groupNeg = t.Column("dgrpstrneg"), groupTwo = t.Column("dgrpstr2");
	for (const auto& row : t.rows) {
		const std::string_view stat = lines::Table::Cell(row, name);
		const auto cell = [&](int column) { return std::string(lines::Table::Cell(row, column)); };
		for (int i = 0; i < MapStats; ++i) {
			if (stat == MapStatNames[i]) {
				out[static_cast<size_t>(i)] = {{cell(pos), cell(two)}, {cell(neg), cell(two)},
				                               {cell(groupPos), cell(groupTwo)}, {cell(groupNeg), cell(groupTwo)}};
			}
		}
	}
	return out;
}

// The boss line, the Experience line and the "at Level" line for `viewer`, the hovering character. Both values need the
// rolls, so an unidentified map has neither; a unique one has no Experience line
inline void MapNotes(const MapData& data, std::string_view code, bool unique, bool identified, const Rolls& rolls,
                     const Viewer& viewer, std::vector<std::string>& out) {
	if (data.tables.maps.find(code) == data.tables.maps.end()) {
		return;
	}
	if (std::string boss = BossLine(code); !boss.empty()) {
		out.push_back(std::move(boss));
	}
	if (!unique && identified) {
		if (const auto value = RollsValue(data.tables, MapClears, code, rolls)) {
			// a value that reads as no change says nothing
			if (std::string line = RollsLine(*value); line != RollsLine(1.0)) {
				out.push_back(std::move(line));
			}
		}
	}
	if (identified) {
		if (auto line = LevelNote(data.tables, code, rolls, viewer)) {
			out.push_back(std::move(*line));
		}
	}
}

// The text without its colour codes (the tooltip's U+E07E form and the strings' U+00FF 'c' form) and outer blanks
inline auto Plain(std::string_view text) -> std::string {
	constexpr std::string_view Raw = "\xC3\xBF"
	                                 "c";
	std::string out;
	for (size_t at = 0; at < text.size();) {
		const std::string_view rest = text.substr(at);
		if (rest.starts_with(lines::Lead)) {
			at += lines::Lead.size() + 1;
		} else if (rest.starts_with(Raw)) {
			at += Raw.size() + 1;
		} else {
			out += text[at++];
		}
	}
	const size_t from = out.find_first_not_of(" \t\r");
	const size_t to = out.find_last_not_of(" \t\r");
	return from == std::string::npos ? std::string {} : out.substr(from, to - from + 1);
}

inline constexpr char PurpleCode = ';';

// `line` without its own colour codes, which would undo `colour`, then the code `after`, the one active after the line
inline void AppendColoured(std::string& out, std::string_view line, char colour, char after) {
	out.append(lines::Lead).append(1, colour);
	for (size_t at = 0; at < line.size();) {
		if (line.substr(at).starts_with(lines::Lead)) {
			at += lines::Lead.size() + 1;
		} else {
			out += line[at++];
		}
	}
	out.append(lines::Lead).append(1, after);
}

struct Recoloured {
	std::string text;
	int red = 0, purple = 0;  // lines coloured
	int missing = 0;          // coloured rolls whose line was not found: they stay as they are
};

// `body` (the item's text, lines in native order) with the line of each coloured roll in its colour. A colour code holds
// for the lines after it, so a recoloured line ends on the code that was active after it before; every other line stays
// byte-identical. `lookup` gives a string key's text in the game's language, empty when unknown.
inline auto Recolour(std::string_view body, const Colours& colours, const Rolls& rolls, const LineKeys& keys,
                     const std::function<std::string(const std::string&)>& lookup) -> Recoloured {
	struct Want {
		std::string first, second;
		size_t stat;
	};
	std::vector<Want> wanted;
	for (size_t i = 0; i < colours.size(); ++i) {
		if (colours[i] == Colour::None) {
			continue;
		}
		const bool negative = rolls.values[i] < 0;
		for (const LineKey* key : {negative ? &keys[i].negative : &keys[i].positive,
		                           negative ? &keys[i].groupNegative : &keys[i].groupPositive}) {
			if (key->first.empty()) {
				continue;
			}
			Want want {Plain(lookup(key->first)), key->second.empty() ? std::string {} : Plain(lookup(key->second)), i};
			if (!want.first.empty() && (key->second.empty() || !want.second.empty())) {
				wanted.push_back(std::move(want));
			}
		}
	}
	Recoloured out;
	std::array<bool, MapStats> found {};
	char code = lines::BlueCode;  // the property colour, where no code came before
	bool first = true;
	for (const std::string_view line : lines::Split(body)) {
		if (!first) {
			out.text += '\n';
		}
		first = false;
		const std::string plain = Plain(line);
		Colour colour = Colour::None;
		for (const Want& want : wanted) {
			if (plain.find(want.first) != std::string::npos && plain.find(want.second) != std::string::npos) {
				found[want.stat] = true;
				colour = std::max(colour, colours[want.stat]);
			}
		}
		code = lines::LastCode(line, code);
		if (colour == Colour::None) {
			out.text += line;
			continue;
		}
		(colour == Colour::Purple ? out.purple : out.red) += 1;
		AppendColoured(out.text, line, colour == Colour::Purple ? PurpleCode : lines::RedCode, code);
	}
	for (size_t i = 0; i < colours.size(); ++i) {
		out.missing += colours[i] != Colour::None && !found[i];
	}
	return out;
}

}  // namespace pd2rx::item_notes::maps
