// pd2rX: while a right-click material is armed (shard_corrupt.h), the mouse cursor is the game's identify cursor
// (BRODIABLO/Diablo#1899, docs/features/right-click-corruption.md). PluginSDK 0.6.0 has no cursor service
// (BRODIABLO/Diablo#1428), so this reads two tables of the game's cursor code and swaps the hand's picture
// (common/armed_cursor.h). No hook. Its own part: if a game update moves the tables, the hand stays and the icon still shows.
#include "shard_corrupt.h"

#include "armed_cursor.h"
#include "log.h"
#include "part_registry.h"
#include "pd2_engine.h"

#include <windows.h>

#include <cstdio>

namespace hotkeys::shard {
namespace {

namespace cursor = pd2rx::armed_cursor;
cursor::Mode* g_modes = nullptr;
const uint64_t* g_identify = nullptr;
cursor::Swap g_swap;  // UI thread
bool g_on = false;

// The gate in entry_uses.inc turns this part off when either table was not found.
void Install(const D2RL::PluginContext*, char* report, size_t size) noexcept {
	g_modes = reinterpret_cast<cursor::Mode*>(d2r::sig::CursorModes.address);
	g_identify = reinterpret_cast<const uint64_t*>(d2r::sig::CursorAimPictures.address);
	std::snprintf(report, size, "an armed material shows the identify cursor");
}

parts::PartReg g_part(34, "armedcursor", Install);  // after armedicon (33), whose frames drive it

}  // namespace

void CursorFrame(bool armed) noexcept {
	if (g_modes == nullptr) {
		return;
	}
	const bool on = g_swap.Set(g_modes, *g_identify, armed);
	if (on != g_on) {
		g_on = on;
		if (Tracing()) {
			plog::Info("armed cursor: %s", on ? "identify" : "hand");
		}
	}
}

}  // namespace hotkeys::shard
