// core-ui: item notes: the Item Notes setting (Options > Gameplay), its saved form, and what a tooltip shows under it.
#pragma once

#include "../corruption_lines.h"
#include "../upgrade_note.h"

#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes {

// The order is the settings dropdown's
enum class Mode { Off = 0, Hold = 1, Always = 2 };

inline constexpr const char* ModeNames[] = {"off", "hold", "always"};
inline constexpr Mode DefaultMode = Mode::Hold;
inline constexpr char GreyCode = '5';

inline auto ModeOf(int index) -> Mode {
	return index == 0 ? Mode::Off : index == 2 ? Mode::Always : DefaultMode;
}

// core-ui-item-notes.toml's `item_notes = "off" | "hold" | "always"`; hold for a file without one
inline auto ParseMode(std::string_view text) -> Mode {
	while (!text.empty()) {
		const size_t eol = text.find('\n');
		const std::string_view line = text.substr(0, eol);
		text = eol == std::string_view::npos ? std::string_view {} : text.substr(eol + 1);
		const size_t key = line.find_first_not_of(" \t");
		if (key == std::string_view::npos || line.substr(key, 10) != "item_notes") {
			continue;
		}
		for (int i = 0; i < 3; ++i) {
			if (line.find("\"" + std::string(ModeNames[i]) + "\"") != std::string_view::npos) {
				return ModeOf(i);
			}
		}
	}
	return DefaultMode;
}

inline auto FileText(Mode mode) -> std::string {
	return "# Item Notes, also in Options > Gameplay: \"off\", \"hold\" (Ctrl) or \"always\"\nitem_notes = \"" +
	       std::string(ModeNames[static_cast<int>(mode)]) + "\"\n";
}

// Whether the setting shows the notes now. `held` is Ctrl.
inline auto Shows(Mode mode, bool held) -> bool { return mode == Mode::Always || (mode == Mode::Hold && held); }

// The colour rule of the notes (BRODIABLO/Diablo#1832), written here only, so a note builds its line without colour
// codes: a label, up to and including its colon, is gold and its value white, "(crafted:" being a second label; a line
// that starts with a number has it white and its words gold; any other line is a how-to or a hint and is grey. Codes a
// note puts on names (runes, gems, elements, "Rare") stay.
inline auto Styled(std::string_view line) -> std::string {
	const auto code = [](char colour) { return std::string(pd2::corruption_lines::Lead) + colour; };
	const std::string gold = code(pd2rx::upgrade_note::GoldCode), white = code(pd2rx::upgrade_note::WhiteCode);
	const size_t colon = line.find(':');
	if (colon == std::string_view::npos) {
		if (line.empty() || line.front() < '0' || line.front() > '9') {
			return code(GreyCode) + std::string(line);
		}
		const size_t space = line.find(' ');
		return space == std::string_view::npos
		           ? white + std::string(line)
		           : white + std::string(line.substr(0, space + 1)) + gold + std::string(line.substr(space + 1));
	}
	std::string out = gold + std::string(line.substr(0, colon + 1)) + white;
	size_t done = colon + 1;
	for (size_t open = line.find('(', done); open != std::string_view::npos; open = line.find('(', open + 1)) {
		size_t end = open + 1;
		while (end < line.size() && (line[end] == ' ' || ((line[end] | 0x20) >= 'a' && (line[end] | 0x20) <= 'z'))) {
			++end;
		}
		if (end == open + 1 || end == line.size() || line[end] != ':') {
			continue;
		}
		out.append(line.substr(done, open + 1 - done)).append(gold);
		out.append(line.substr(open + 1, end - open)).append(white);
		done = end + 1;
	}
	return out.append(line.substr(done));
}

// The tooltip's addition, top to bottom; empty for none. `coloured`: the item has lines the setting recolours (a map's
// danger rolls), which also earn the hint. `highlights` (highlights.h) is already coloured text and needs no key.
inline auto Compose(Mode mode, bool held, const std::vector<std::string>& notes, bool coloured = false,
                    std::string_view highlights = {}) -> std::string {
	std::string out;
	if (mode == Mode::Off) {
		return out;
	}
	out = highlights;
	if (notes.empty() && !coloured) {
		return out;
	}
	if (!Shows(mode, held)) {
		out += out.empty() ? "" : "\n";
		return out + pd2::corruption_lines::Lead.data() + GreyCode + "Hold Ctrl for item notes";
	}
	for (const std::string& note : notes) {
		out += out.empty() ? "" : "\n";
		out += Styled(note);
		// a coloured note must not colour the next one
		out += std::string(pd2::corruption_lines::Lead) + pd2rx::upgrade_note::WhiteCode;
	}
	return out;
}

}  // namespace pd2rx::item_notes
