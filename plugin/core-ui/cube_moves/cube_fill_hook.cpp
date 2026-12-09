// pd2rX (BRODIABLO/Diablo#857): items moved into the Cube fill it from the bottom-right, ported from RuffnecKk's Cube Quick
// Move 1.0.4 (plugin-dev/cube-quick-move in the Diablo workspace). The rule is plugin/common/cube_fill.h.
//
// D2R's free-cell search (captured image 0x3865b0: inventory, item, inventory record, &x, &y, page) serves every automatic
// placement: Ctrl + click, the SDK's Automatic moves, pickups. Its hook keeps D2R's answer and, only when it found room on
// the Cube's page (3) for an item taller than one row, moves the cell to the bottom-right free one of the same grid. The
// grid is read the way the search reads it: the item's dimensions, its data context and the grid context it builds, then
// the occupancy grid of page + 2. Those four helpers are the calls the search makes at +0x11a, +0x14c, +0x15d and +0x170,
// read from its body (two of them have byte-identical twins, so no signature of their own is unique).
// The donor limited the change to the 27 call sites that can pass the Cube page; the other callers never pass page 3, so
// the page test alone gives the same result without a list of fixed addresses.
// No SDK service reaches item placement, hence the hook.
#include "../../core-events/part_registry.h"
#include "cube_fill.h"

#include "log.h"
#include "sig.h"
#include "sig_hook.h"

#include <D2RLPlugin/api.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <initializer_list>

namespace cube_fill_hook {

namespace {

namespace rule = pd2rx::cube_fill;

using SearchFn = int32_t (*)(void*, void*, int32_t, int32_t*, int32_t*, uint8_t) noexcept;
using DimensionsFn = void (*)(void*, uint8_t*, uint8_t*, const char*, int32_t) noexcept;
using DataContextFn = uint8_t (*)(void*) noexcept;
using GridContextFn = void (*)(uint8_t, int32_t, int32_t, void*) noexcept;
using OccupancyFn = void* (*)(void*, int32_t, void*) noexcept;

SearchFn g_search = nullptr;
DimensionsFn g_dimensions = nullptr;
DataContextFn g_dataContext = nullptr;
GridContextFn g_gridContext = nullptr;
OccupancyFn g_occupancy = nullptr;
std::atomic<uint32_t> g_moved {0};
std::atomic<uint32_t> g_kept {0};  // a Cube search whose cell could not be read: D2R's stays
std::atomic<bool> g_keptLogged {false};

constexpr const char* SearchSig = "40 55 53 56 57 41 54 41 56 41 57 48 8b ec 48 83 ec 60 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 f0";
constexpr uint8_t SearchEntry[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8b, 0xec, 0x48, 0x83, 0xec, 0x60};

// The occupancy grid: width and height bytes at +0x10/+0x11, the cell array at +0x18 (one pointer per cell, null when free)
auto ReadCell(void* item, void* inventory, int32_t record, uint8_t page, int32_t* x, int32_t* y) noexcept -> bool {
	uint8_t width = 0, height = 0;
	g_dimensions(item, &width, &height, "cube_fill", 0);
	if (!rule::Applies(1, page, width, height)) {
		return false;
	}
	alignas(8) uint8_t context[32] = {};
	g_gridContext(g_dataContext(item), record, 0, context);
	const auto* grid = static_cast<const uint8_t*>(g_occupancy(inventory, static_cast<int32_t>(page) + 2, context));
	return grid != nullptr &&
	       rule::BottomRight(*reinterpret_cast<const uintptr_t* const*>(grid + 0x18), grid[0x10], grid[0x11], width, height, x, y);
}

auto TryCell(void* item, void* inventory, int32_t record, uint8_t page, int32_t* x, int32_t* y, bool* faulted) noexcept -> bool {
	__try {
		return ReadCell(item, inventory, record, page, x, y);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		*faulted = true;
		return false;
	}
}

auto Search(void* inventory, void* item, int32_t record, int32_t* x, int32_t* y, uint8_t page) noexcept -> int32_t {
	const int32_t found = g_search(inventory, item, record, x, y, page);
	if (found == 0 || page != rule::CubePage || inventory == nullptr || item == nullptr || x == nullptr || y == nullptr) {
		return found;
	}
	const int32_t nativeX = *x, nativeY = *y;
	bool faulted = false;
	if (TryCell(item, inventory, record, page, x, y, &faulted)) {
		++g_moved;
		return found;
	}
	*x = nativeX;
	*y = nativeY;
	if (faulted) {
		++g_kept;
		if (!g_keptLogged.exchange(true)) plog::Warn("cube fill: the Cube grid could not be read; D2R's cell %d,%d stays", nativeX, nativeY);
	}
	return found;
}

auto BytesAre(uint64_t address, size_t at, std::initializer_list<uint8_t> bytes) noexcept -> bool {
	const auto* p = reinterpret_cast<const uint8_t*>(address) + at;
	size_t i = 0;
	for (const uint8_t b : bytes) if (p[i++] != b) return false;
	return true;
}

// The E8 call at `at` in the search's body, checked by the bytes around it; 0 when they differ
auto CallTarget(uint64_t fn, size_t at) noexcept -> uint64_t {
	return BytesAre(fn, at, {0xe8}) ? fn + at + 5 + *reinterpret_cast<const int32_t*>(fn + at + 1) : 0;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	uint64_t rva = 0;
	if (sigscan::ScanUnique(context->exeBase, SearchSig, 0, &rva) != 1) {
		std::snprintf(report, size, "FAILED (free-cell search signature not found)");
		return;
	}
	const uint64_t fn = context->exeBase + rva;
	// the bytes each helper call sits in: dimensions (rcx = item, &w, &h), data context (rcx = item), grid context, page + 2 then occupancy
	if (!BytesAre(fn, 0x110, {0x8d, 0x45, 0xd0, 0x48, 0x8b, 0xcb, 0x48, 0x8d, 0x55, 0xd2, 0xe8}) ||
	    !BytesAre(fn, 0x149, {0x48, 0x8b, 0xcb, 0xe8}) || !BytesAre(fn, 0x151, {0x0f, 0xb6, 0xc8, 0x4c, 0x8d, 0x4d, 0xd8, 0x45, 0x33, 0xc0, 0x8b, 0xd6, 0xe8}) ||
	    !BytesAre(fn, 0x162, {0x0f, 0xb6, 0x55, 0x68, 0x4c, 0x8d, 0x45, 0xd8, 0x83, 0xc2, 0x02, 0x48, 0x8b, 0xcf, 0xe8})) {
		std::snprintf(report, size, "FAILED (the free-cell search's body changed)");
		return;
	}
	g_dimensions = reinterpret_cast<DimensionsFn>(CallTarget(fn, 0x11a));
	g_dataContext = reinterpret_cast<DataContextFn>(CallTarget(fn, 0x14c));
	g_gridContext = reinterpret_cast<GridContextFn>(CallTarget(fn, 0x15d));
	g_occupancy = reinterpret_cast<OccupancyFn>(CallTarget(fn, 0x170));
	if (!sigscan::HookBySignature(context, "CubeFreeCell", SearchSig, 0, SearchEntry, sizeof SearchEntry, Search, &g_search)) {
		std::snprintf(report, size, "FAILED (free-cell search hook refused)");
		return;
	}
	std::snprintf(report, size, "the Cube fills from the bottom-right");
}

void State(const parts::Part&, char* out, size_t size) noexcept {
	std::snprintf(out, size, "moved %u, kept %u", g_moved.load(), g_kept.load());
}

PartReg g_part(35, "cubefill", Install, {}, State);  // pd2rX (#857): Cube moves fill from the bottom-right; a native hook

}  // namespace

}  // namespace cube_fill_hook
