// PD2's Show Item Quantity (#359): every stack drawn in an item grid (inventory, cube, stash) shows its quantity at
// the bottom right of its picture, drawn by D2R's own text renderer right after the picture.
#pragma once

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace item_quantity {

// D2R's grid item draw (widget, item), resolved by this unique signature, never by a fixed RVA (BRODIABLO/Diablo#990).
// It spans the function from its entry (test rdx,rdx / jz / push rsi / push rdi / sub rsp,0x68) to its item picture call;
// every rel32 and the __LINE__ immediate are wildcards. The hook replays this body, so the functions and the scale it
// calls are read from the match too: a draw that moved takes its callees along, and a different body matches nothing.
constexpr const char* GridItemDrawPattern =
    "48 85 d2 0f 84 ?? ?? ?? ?? 56 57 48 83 ec 68 48 8b f9 48 89 5c 24 60 48 8b 49 30 48 8b f2 0f 29 74 24 50 c6 84 24 9c 00 "
    "00 00 00 48 85 c9 74 0a e8 ?? ?? ?? ?? 0f 28 f0 eb 08 f3 0f 10 35 ?? ?? ?? ?? f3 0f 59 b7 80 00 00 00 4c 8d 0d ?? ?? ?? "
    "?? 4c 8d 84 24 88 00 00 00 c7 44 24 20 ?? ?? ?? ?? 48 8d 94 24 90 00 00 00 48 8b ce e8 ?? ?? ?? ?? 48 8b 1f 48 8d 54 "
    "24 30 4c 8b c6 48 8b cf ff 93 c0 00 00 00 0f b6 8c 24 90 00 00 00 48 8d 54 24 38 44 0f b6 84 24 88 00 00 00 49 c1 e0 "
    "20 4c 8b 08 4c 0b c1 48 8b cf ff 93 f8 00 00 00 8b 54 24 3c 4c 8d 8c 24 98 00 00 00 8b 44 24 38 0f 28 d6 48 c1 e2 20 "
    "48 8b ce 48 0b d0 e8 ?? ?? ?? ??";
constexpr size_t GridItemDrawSize = 0xd0;  // the pattern's length

// What the draw calls, in its order, as RVAs
struct GridCallees {
	uint64_t widgetScale;  // (parent widget) -> UI scale
	uint64_t baseScale;    // the float it uses for a null parent
	uint64_t itemCells;    // (item, u8* width, u8* height, file, line)
	uint64_t itemPicture;  // (item, y << 32 | x, scale, out)
};

// The rel32 operand at `at` of the instruction ending at `next`, as an RVA (the match lies at `matchRva`)
constexpr auto RelTarget(const uint8_t* match, uint64_t matchRva, uint32_t at, uint32_t next) noexcept -> uint64_t {
	const int32_t rel = static_cast<int32_t>(static_cast<uint32_t>(match[at]) | static_cast<uint32_t>(match[at + 1]) << 8 |
	                                         static_cast<uint32_t>(match[at + 2]) << 16 | static_cast<uint32_t>(match[at + 3]) << 24);
	return matchRva + next + static_cast<int64_t>(rel);
}

// The callees of the draw matched at `match` (RVA `matchRva`): call / movss rip / call / call
constexpr auto CalleesOf(const uint8_t* match, uint64_t matchRva) noexcept -> GridCallees {
	return {RelTarget(match, matchRva, 0x31, 0x35), RelTarget(match, matchRva, 0x3e, 0x42), RelTarget(match, matchRva, 0x6d, 0x71),
	        RelTarget(match, matchRva, 0xcc, 0xd0)};
}

// The rect the number is aligned in (right, bottom): the item's picture rect {x, y, width, height} in screen px, `pad`
// px in from its right and bottom edges.
struct Rect {
	int32_t x, y, width, height;
};
constexpr auto TextRect(Rect picture, int32_t pad) noexcept -> Rect {
	return {picture.x, picture.y, picture.width - pad, picture.height - pad};
}

// Hooks the grid item draw, found by GridItemDrawPattern; a pattern that does not match exactly once turns off this part
// only. Returns the report for the log.
void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

// `line` (a tooltip's Quantity line) with its two numbers `was` and `wasMax` replaced by a tab cell's count and limit, into
// `out`; returns its length, 0 when the numbers are not both there or it does not fit.
inline auto CellLine(std::string_view line, int32_t was, int32_t wasMax, uint32_t count, uint32_t limit, char* out, uint32_t size) noexcept
    -> uint32_t {
	char first[12], second[12];
	std::snprintf(first, sizeof(first), "%d", was);
	std::snprintf(second, sizeof(second), "%d", wasMax);
	const size_t max = line.rfind(second);
	const size_t at = max == std::string_view::npos || max == 0 ? max : line.rfind(first, max - 1);
	const size_t firstEnd = at + std::strlen(first), secondEnd = max + std::strlen(second);
	if (max == std::string_view::npos || max == 0 || at == std::string_view::npos || firstEnd > max) {
		return 0;
	}
	const int length = std::snprintf(out, size, "%.*s%u%.*s%u%.*s", static_cast<int>(at), line.data(), count, static_cast<int>(max - firstEnd),
	                                 line.data() + firstEnd, limit, static_cast<int>(line.size() - secondEnd), line.data() + secondEnd);
	return length > 0 && static_cast<uint32_t>(length) < size ? static_cast<uint32_t>(length) : 0;
}

// The tab items whose tooltip has no Quantity line of its own to edit, because D2R does not stack them, but whose cell shows
// the count: the Materials rows of misc.txt with stackable 0 and a `spelldesc` other than 1 (1 replaces the item's text, so
// those cells show no count). tools/tests/test_tab_count_lines.py holds the list to the table.
inline constexpr std::string_view UnstackedCells[] = {"rvs ", "ua1 ", "ua2 ", "ua3 ", "ua4 ", "ua5 "};
inline auto IsUnstackedCell(uint32_t code) noexcept -> bool {
	for (const std::string_view cell : UnstackedCells) {
		if (std::memcmp(cell.data(), &code, sizeof(code)) == 0) {
			return true;
		}
	}
	return false;
}

// `body` (a whole tooltip, its lowest line first) with a Quantity line as its lowest, into `out`; `format` is D2R's
// "Quantity: %d of %d". The line goes after the colour code that opens the body. Returns the length, 0 when the format has
// not its two numbers or the text does not fit.
inline auto AddCountLine(std::string_view body, std::string_view format, uint32_t count, uint32_t limit, char* out, uint32_t size) noexcept
    -> uint32_t {
	const size_t first = format.find("%d");
	const size_t second = first == std::string_view::npos ? first : format.find("%d", first + 2);
	if (second == std::string_view::npos) {
		return 0;
	}
	constexpr std::string_view Colour = "\xEE\x81\xBE" "0";
	const std::string_view rest = body.starts_with(Colour) ? body.substr(Colour.size()) : body;
	const int length = std::snprintf(out, size, "%s%.*s%u%.*s%u%.*s\n%.*s", Colour.data(), static_cast<int>(first), format.data(), count,
	                                 static_cast<int>(second - first - 2), format.data() + first + 2, limit,
	                                 static_cast<int>(format.size() - second - 2), format.data() + second + 2, static_cast<int>(rest.size()),
	                                 rest.data());
	return length > 0 && static_cast<uint32_t>(length) < size ? static_cast<uint32_t>(length) : 0;
}

// Whether `widget` (a UiFocus widget path) is the Gems/Materials/Runes tab cell of the item code `code`: such a cell is named
// "advancedstash<tab>/<item code>".
inline auto IsCellOf(std::string_view widget, uint32_t code) noexcept -> bool {
	const size_t slash = widget.rfind('/');
	if (!widget.starts_with("advancedstash") || slash == std::string_view::npos) {
		return false;
	}
	const std::string_view leaf = widget.substr(slash + 1);
	if (leaf.size() < 3 || leaf.size() > 4) {
		return false;
	}
	char text[4] = {' ', ' ', ' ', ' '};
	std::memcpy(text, leaf.data(), leaf.size());
	return std::memcmp(text, &code, sizeof(text)) == 0;
}

// Listens for tooltips so a Gems/Materials/Runes tab cell shows its count of the tab's limit (#1827). Returns the report
// for the log.
void InstallTabTooltip(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

// The counters, for the status command.
void Counters(char* out, size_t size) noexcept;

}  // namespace item_quantity
