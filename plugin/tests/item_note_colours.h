// The colour rule of the item notes (BRODIABLO/Diablo#1832), as the checks read it back from a line as shown
#pragma once

#include "../common/item_notes/mode.h"

#include <string>
#include <string_view>

namespace note_colours {

struct Read {
	std::string text, colours;  // without codes, and the code each byte shows in ('-' before the first)
};

inline auto ReadLine(std::string_view line) -> Read {
	Read out;
	char code = '-';
	for (size_t at = 0; at < line.size();) {
		if (line.substr(at).starts_with(pd2::corruption_lines::Lead)) {
			code = line[at + pd2::corruption_lines::Lead.size()];
			at += pd2::corruption_lines::Lead.size() + 1;
		} else {
			out.text += line[at++];
			out.colours += code;
		}
	}
	return out;
}

// Whether `line` as shown keeps the rule: a label gold up to its colon and its value not gold; a leading number white
// and its words gold; anything else grey
inline auto FollowsRule(std::string_view line) -> bool {
	const Read r = ReadLine(line);
	const size_t colon = r.text.find(':');
	if (colon != std::string::npos) {
		const size_t value = r.text.find_first_not_of(' ', colon + 1);
		const size_t after = r.colours.find_first_not_of('4');
		return value == std::string::npos ? after == std::string::npos : after == colon + 1 && r.colours[value] != '4';
	}
	const std::string_view number = std::string_view(r.text).substr(r.text.starts_with('~') ? 1 : 0);
	if (!number.empty() && number.front() >= '0' && number.front() <= '9') {
		const size_t word = r.text.find(' ') + 1;
		return word != 0 && r.colours.substr(0, word) == std::string(word, '0') &&
		       r.colours.substr(word) == std::string(r.colours.size() - word, '4');
	}
	return !r.text.empty() && r.colours == std::string(r.colours.size(), '5');
}

// A note's line as shown: it keeps the rule and its text is the note's own
inline auto Keeps(const std::string& note) -> bool {
	const std::string shown = pd2rx::item_notes::Styled(note);
	return FollowsRule(shown) && ReadLine(shown).text == ReadLine(note).text;
}

}  // namespace note_colours
