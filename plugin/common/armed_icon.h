// core-ui: pd2rX, where the armed material's icon goes beside the mouse cursor, and when it is drawn (BRODIABLO/Diablo#1899).
// Client pixels of the game window. No engine or SDK types, so plugin/tests/armed_icon_check.cpp covers it.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace pd2rx::armed_icon {

struct Facts {
	uint32_t code = 0;        // the armed material, 0 when none is
	bool pointer = false;     // the pointer was read
	bool controller = false;  // a pad has the input: there is no cursor to stand beside
	float x = 0, y = 0;       // the click point
	float width = 0, height = 0;  // the window's client area
};

constexpr auto Shown(const Facts& f) noexcept -> bool {
	return f.code != 0 && f.pointer && !f.controller && f.x >= 0 && f.y >= 0 && f.x < f.width && f.y < f.height;
}

struct Box {
	float left = 0, top = 0, right = 0, bottom = 0;
};

// The tooltip of the inventory item under the cursor
struct Tip {
	int lines = 0;  // 0: no tooltip
	float itemTop = 0, itemBottom = 0;
};
constexpr auto Lines(std::string_view text) noexcept -> int {
	while (!text.empty() && text.back() == '\n') {
		text.remove_suffix(1);
	}
	return text.empty() ? 0 : 1 + static_cast<int>(std::count(text.begin(), text.end(), '\n'));
}

inline constexpr float ArtHeight = 2160;  // the HD item art is drawn for this height: a 1x1 item is 98 pixels there
// At ArtHeight:
inline constexpr float Side = 74;   // the icon's longer side, three quarters of an inventory cell
inline constexpr float Plate = 86;  // the dark square behind it
inline constexpr float Hand = 78;   // from the click point past the hand cursor to the plate
inline constexpr float Gap = 12;    // from the click point when the plate stands left of it, and from a tooltip
inline constexpr float TipLine = 54, TipEdges = 48;  // the game's item tooltip: measured, no SDK service tells its place

// Where the game draws the tooltip: above the item; below it when there is no room, and up from the window's bottom edge
// when there is none there either, over the item
constexpr auto TipSpan(const Tip& tip, float height) noexcept -> Box {
	const float tall = (static_cast<float>(tip.lines) * TipLine + TipEdges) * height / ArtHeight;
	const float top = tip.itemTop - tall >= 0 ? tip.itemTop - tall : std::min(tip.itemBottom, height - tall);
	return {0, top, 0, top + tall};
}

// The plate: right of the hand and level with the click point; left of the point where the right side has no room; just above
// or below a tooltip it would cover. False: that tooltip leaves no room.
constexpr auto Place(const Facts& f, const Tip& tip, Box* plate) noexcept -> bool {
	const float unit = f.height / ArtHeight, side = Plate * unit, gap = Gap * unit;
	float left = f.x + Hand * unit;
	if (left + side > f.width) {
		left = std::max(f.x - gap - side, 0.0f);
	}
	float top = std::clamp(f.y - side / 2, 0.0f, std::max(f.height - side, 0.0f));
	if (tip.lines > 0) {
		const Box span = TipSpan(tip, f.height);
		if (top < span.bottom && top + side > span.top) {
			const float above = span.top - gap - side, below = span.bottom + gap;
			const bool canAbove = above >= 0, canBelow = below + side <= f.height;
			if (!canAbove && !canBelow) {
				return false;
			}
			top = canAbove && (!canBelow || top - above < below - top) ? above : below;
		}
	}
	*plate = {left, top, left + side, top + side};
	return true;
}

// The art in the middle of the plate, in its own proportions
constexpr auto Art(const Box& plate, float imageWidth, float imageHeight) noexcept -> Box {
	const float scale = (plate.right - plate.left) * Side / Plate / std::max({imageWidth, imageHeight, 1.0f});
	const float x = (plate.left + plate.right) / 2, y = (plate.top + plate.bottom) / 2;
	const float w = imageWidth * scale / 2, h = imageHeight * scale / 2;
	return {x - w, y - h, x + w, y + h};
}

}  // namespace pd2rx::armed_icon
