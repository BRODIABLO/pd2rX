// core-ui: pd2rX tooltip separator (BRODIABLO/Diablo#1346), a gold dashed line between an item's last white base line (Required
// Level, Max Sockets or the weapon class line) and its first blue property line. A string cannot place it, as it does
// not know whether its line is the last white one; the property-line builder (corruption_marks.cpp) knows where the
// blue lines start. No engine or Windows types (tests/tooltip_separator_check.cpp).
#pragma once

#include "corruption_lines.h"

#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>

namespace pd2rx::tooltip_separator {

inline constexpr char GoldCode = '4';
inline constexpr std::string_view Dashes = "-----------------------------";  // the Remodded bar's length

// `text` grew from `from` bytes by the item's property lines, bottom line first (D2R draws the buffer bottom-up), so
// their top line is the last one. The bar goes after it, in gold, and ends on the colour that was active before it,
// as a red corruption line does. A trailing newline stays last. False, and `text` untouched, when the build added no
// line or the result would not fit in `size` bytes with its terminator.
inline auto Add(char* text, size_t size, size_t from) -> bool {
	namespace lines = pd2::corruption_lines;
	const std::string_view all(text, strnlen(text, size));
	if (from >= all.size() || all.find_first_not_of("\r\n", from) == std::string_view::npos) {
		return false;
	}
	const bool newline = all.back() == '\n';
	std::string out(all.substr(0, newline ? all.size() - 1 : all.size()));
	const char before = lines::LastCode(out, lines::BlueCode);
	out.append(1, '\n').append(lines::Lead).append(1, GoldCode).append(Dashes).append(lines::Lead).append(1, before);
	if (newline) {
		out += '\n';
	}
	if (out.size() + 1 > size) {
		return false;
	}
	std::memcpy(text, out.c_str(), out.size() + 1);
	return true;
}

// A gem's or rune's tooltip builds each category's lines (Weapons, Armor, Helms, Shields) alone, from an empty buffer,
// then prints the category label before the top line and a comma after every line but the bottom one (seen in game,
// 2026-12-21). So the bar goes under the category: it is the bottom line. Each property line is blue and ends black, and
// the top line is a black dot, so the label stands on its own line and the commas the caller adds after them do not
// show on the tooltip's black background. Same return as Add.
inline constexpr char BlackCode = '6';
inline auto AddSocketable(char* text, size_t size, size_t from) -> bool {
	namespace lines = pd2::corruption_lines;
	const std::string_view all(text, strnlen(text, size));
	if (from >= all.size() || all.find_first_not_of("\r\n", from) == std::string_view::npos) {
		return false;
	}
	const bool newline = all.back() == '\n';
	std::string out(all.substr(0, from));
	out.append(lines::Lead).append(1, GoldCode).append(Dashes).append(lines::Lead).append(1, lines::BlueCode);
	const std::string_view body = all.substr(from);
	for (size_t at = 0; at < body.size();) {
		size_t end = body.find('\n', at);
		if (end == std::string_view::npos) {
			end = body.size();
		}
		std::string_view line = body.substr(at, end - at);
		if (!line.empty() && line.back() == '\r') {
			line.remove_suffix(1);
		}
		if (!line.empty()) {
			out.append(1, '\n');
			if (line.substr(0, lines::Lead.size()) != lines::Lead) {
				out.append(lines::Lead).append(1, lines::BlueCode);
			}
			out.append(line).append(lines::Lead).append(1, BlackCode);
		}
		at = end + 1;
	}
	out.append(1, '\n').append(lines::Lead).append(1, BlackCode).append(1, '.');
	if (newline) {
		out += '\n';
	}
	if (out.size() + 1 > size) {
		return false;
	}
	std::memcpy(text, out.c_str(), out.size() + 1);
	return true;
}

}  // namespace pd2rx::tooltip_separator
