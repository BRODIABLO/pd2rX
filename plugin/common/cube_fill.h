// core-ui: pd2rX (BRODIABLO/Diablo#857): the Cube fills from the bottom-right, as RuffnecKk's Cube Quick Move did. No engine
// types, so a host check covers it (plugin/tests/cube_fill_check.cpp). cube_moves/cube_fill_hook.cpp asks it for the cell once
// D2R's own free-cell search has found room in the Cube.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pd2rx::cube_fill {

inline constexpr uint8_t CubePage = 3;  // the inventory page D2R's free-cell search takes for the Cube

// Only a Cube search that found room is moved; any other page keeps D2R's cell. D2R already sends a one-row item to the
// bottom-right (Cube Quick Move's mission, plugin-dev/cube-quick-move), so only taller items are moved, as that plugin did.
constexpr auto Applies(int32_t found, uint8_t page, uint8_t width, uint8_t height) noexcept -> bool {
	return found != 0 && page == CubePage && width != 0 && height > 1;
}

// The free cell nearest the bottom-right for an item of width x height: rightmost column first, then lowest row.
// `cells` is the grid's occupancy, row by row, non-zero where an item lies. False (and no write) when it does not fit.
inline auto BottomRight(const uintptr_t* cells, uint8_t gridWidth, uint8_t gridHeight, uint8_t width, uint8_t height,
                        int32_t* x, int32_t* y) noexcept -> bool {
	if (cells == nullptr || x == nullptr || y == nullptr || width == 0 || height == 0 || width > gridWidth || height > gridHeight) {
		return false;
	}
	for (int32_t left = gridWidth - width; left >= 0; --left) {
		for (int32_t top = gridHeight - height; top >= 0; --top) {
			bool free = true;
			for (int32_t row = 0; row < height && free; ++row) {
				for (int32_t column = 0; column < width && free; ++column) {
					free = cells[static_cast<size_t>(top + row) * gridWidth + static_cast<size_t>(left + column)] == 0;
				}
			}
			if (free) {
				*x = left;
				*y = top;
				return true;
			}
		}
	}
	return false;
}

}  // namespace pd2rx::cube_fill
