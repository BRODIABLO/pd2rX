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
	// PlaceBottomRight: the first Exact cell that takes the item is BottomRight's, for any grid and item size
	bool same = true;
	for (int fill = 0; fill < 4 && same; ++fill) {
		uintptr_t cube[W * H] = {};
		if (fill >= 1) cube[3 * W + 2] = 1;
		if (fill >= 2) for (int row = 0; row < H; ++row) cube[row * W + 2] = 1;
		if (fill >= 3) cube[3 * W + 0] = cube[3 * W + 1] = 1;
		for (uint8_t w = 1; w <= 3 && same; ++w) {
			for (uint8_t h = 1; h <= 4 && same; ++h) {
				int32_t wantX = -1, wantY = -1, gotX = -1, gotY = -1, tries = 0;
				const bool want = BottomRight(cube, W, H, w, h, &wantX, &wantY);
				const bool got = PlaceBottomRight([&](int32_t px, int32_t py) {
					++tries;
					if (px + w > W || py + h > H) return false;  // the SDK refuses a cell the item does not fit at
					for (int row = 0; row < h; ++row) for (int column = 0; column < w; ++column) if (cube[(py + row) * W + px + column] != 0) return false;
					gotX = px;
					gotY = py;
					return true;
				});
				same = got == want && (!got || (gotX == wantX && gotY == wantY)) && tries <= MaxSide * MaxSide;
			}
		}
	}
	CHECK("Exact tries in bottom-right order take BottomRight's cell", same);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
