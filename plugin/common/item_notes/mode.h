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

// The tooltip's addition, top to bottom; empty for none. `coloured`: the item has lines the setting recolours (a map's
// danger rolls), which also earn the hint.
inline auto Compose(Mode mode, bool held, const std::vector<std::string>& notes, bool coloured = false) -> std::string {
	std::string out;
	if (mode == Mode::Off || (notes.empty() && !coloured)) {
		return out;
	}
	if (!Shows(mode, held)) {
		return std::string(pd2::corruption_lines::Lead) + GreyCode + "Hold Ctrl for item notes";
	}
	for (const std::string& note : notes) {
		out += out.empty() ? "" : "\n";
		out += note;
		// a coloured note must not colour the next one
		out += std::string(pd2::corruption_lines::Lead) + pd2rx::upgrade_note::WhiteCode;
	}
	return out;
}

}  // namespace pd2rx::item_notes
