// Reading D2R tooltip text (#307, #661). A line carries its color as an escape: a lead character, an optional `c`, and a
// code character (`ÿc3`). The lead is "ÿ" as UTF-8 (C3 BF) or one byte (FF). The lines of the preview can come bottom-up,
// the name last. Pure: no SDK, no game.
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace tooltip_text {

struct Line {
	char code = 0;     // the first color code on the line, 0 for none
	std::string text;  // the line without its escapes
	std::string raw;   // the line as the game wrote it, escapes included
};

constexpr auto IsCodeChar(char c) noexcept -> bool {
	return (c >= '0' && c <= '9') || c == ':' || c == ';';
}

// The bytes of the escape at `p` (0 when there is none) and its code character in `code`.
inline auto EscapeLength(const char* p, char& code) noexcept -> size_t {
	size_t lead = 0;
	if (static_cast<unsigned char>(p[0]) == 0xc3 && static_cast<unsigned char>(p[1]) == 0xbf) {
		lead = 2;
	} else if (static_cast<unsigned char>(p[0]) == 0xff) {
		lead = 1;
	} else if ((static_cast<unsigned char>(p[0]) == 0xee || static_cast<unsigned char>(p[0]) == 0xef) &&
	           (static_cast<unsigned char>(p[1]) & 0xc0) == 0x80 && (static_cast<unsigned char>(p[2]) & 0xc0) == 0x80) {
		lead = 3;  // a private-use character, U+E000-U+FFFF: the 1.4.0 preview writes EE 81 BE before the code (live, #661)
	} else {
		return 0;
	}
	const size_t skip = p[lead] == 'c' ? 1 : 0;
	if (!IsCodeChar(p[lead + skip])) {
		return 0;
	}
	code = p[lead + skip];
	return lead + skip + 1;
}

// Splits tooltip text into lines on '\n', ignoring '\r' and empty lines.
inline auto Split(const char* text) -> std::vector<Line> {
	std::vector<Line> lines;
	Line line;
	auto flush = [&] {
		if (line.text.find_first_not_of(" \t") != std::string::npos) {  // whitespace-only lines are dropped too
			lines.push_back(std::move(line));
		}
		line = {};
	};
	for (const char* p = text; *p != '\0'; ++p) {
		if (*p == '\n') {
			flush();
			continue;
		}
		if (*p == '\r') {
			continue;
		}
		char code = 0;
		if (const size_t escape = EscapeLength(p, code); escape != 0) {
			line.raw.append(p, escape);
			line.code = line.code == 0 ? code : line.code;
			p += escape - 1;
			continue;
		}
		line.text.push_back(*p);
		line.raw.push_back(*p);
	}
	flush();
	return lines;
}

// D2's hover text can keep its lines bottom-up, with the name last. The name lines carry the quality's color code, so the
// text reads bottom-up when the first line does not and a later line does. A line after the name that carries another
// code (or none) does not hide the order.
inline auto BottomUp(const std::vector<Line>& lines, char code) noexcept -> bool {
	return lines.size() >= 2 && lines.front().code != code &&
	       std::any_of(lines.begin() + 1, lines.end(), [code](const Line& line) { return line.code == code; });
}

// The index of the item's name in the lines as the game wrote them. Top-down: the first line. Bottom-up: the last line
// when it carries no code or the quality's (live 1.4.0, #661: the rare name "Beast Bite (81)" is the last line and has no
// escape; the base line above it has the quality code); else, after a trailing line in another code, the last line in
// the quality's code.
inline auto NameIndex(const std::vector<Line>& lines, char code) noexcept -> size_t {
	if (lines.empty() || !BottomUp(lines, code)) {
		return 0;
	}
	if (lines.back().code == 0 || lines.back().code == code) {
		return lines.size() - 1;
	}
	for (size_t i = lines.size(); i-- > 0;) {
		if (lines[i].code == code) {
			return i;
		}
	}
	return lines.size() - 1;
}

// A display copy of the lines, top-down: reversed when they came bottom-up. The game's own order stays for setTooltipText.
inline auto TopDown(const std::vector<Line>& lines, char code) -> std::vector<Line> {
	std::vector<Line> out = lines;
	if (BottomUp(lines, code)) {
		std::reverse(out.begin(), out.end());
	}
	return out;
}

// The raw lines joined with '\n', the form setTooltipText takes.
inline auto JoinRaw(const std::vector<Line>& lines) -> std::string {
	std::string out;
	for (const Line& line : lines) {
		out += out.empty() ? "" : "\n";
		out += line.raw;
	}
	return out;
}

}  // namespace tooltip_text
