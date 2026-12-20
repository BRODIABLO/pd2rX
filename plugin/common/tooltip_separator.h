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

}  // namespace pd2rx::tooltip_separator
