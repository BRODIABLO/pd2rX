// Host self-check of plugin/common/cube_fill.h (BRODIABLO/Diablo#857): the Cube fills from the bottom-right.
#include "cube_fill.h"

#include <cstdio>

using namespace pd2rx::cube_fill;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	constexpr uint8_t W = 3, H = 4;  // the Cube's grid
	uintptr_t grid[W * H] = {};
	int32_t x = -1, y = -1;
	CHECK("empty Cube: a 1x1 lands bottom-right", BottomRight(grid, W, H, 1, 1, &x, &y) && x == 2 && y == 3);
	CHECK("empty Cube: a 2x3 lands against the right and the bottom", BottomRight(grid, W, H, 2, 3, &x, &y) && x == 1 && y == 1);
	grid[3 * W + 2] = 1;  // bottom-right cell taken
	CHECK("bottom-right taken: the cell above it", BottomRight(grid, W, H, 1, 1, &x, &y) && x == 2 && y == 2);
	for (int row = 0; row < H; ++row) grid[row * W + 2] = 1;  // right column full
	CHECK("right column full: the next column, bottom", BottomRight(grid, W, H, 1, 1, &x, &y) && x == 1 && y == 3);
	CHECK("a 2-wide item needs two free columns", BottomRight(grid, W, H, 2, 1, &x, &y) && x == 0 && y == 3);
	for (uintptr_t& cell : grid) cell = 1;
	x = y = -7;
	CHECK("full Cube: no cell, nothing written", !BottomRight(grid, W, H, 1, 1, &x, &y) && x == -7 && y == -7);
	CHECK("too big for the grid", !BottomRight(grid, W, H, 4, 1, &x, &y) && !BottomRight(nullptr, W, H, 1, 1, &x, &y));
	CHECK("only a Cube search that found room", Applies(1, CubePage, 1, 2) && !Applies(0, CubePage, 1, 2) &&
	                                               !Applies(1, 0, 1, 2) && !Applies(1, 4, 1, 2) && !Applies(1, CubePage, 0, 2));
	CHECK("a one-row item keeps D2R's own bottom-right cell", !Applies(1, CubePage, 1, 1) && !Applies(1, CubePage, 2, 1));
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
