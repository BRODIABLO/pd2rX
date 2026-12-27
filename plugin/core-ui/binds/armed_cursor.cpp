// pd2rX: while a right-click material is armed (shard_corrupt.h), the mouse cursor is the game's identify cursor
// (BRODIABLO/Diablo#1899, docs/features/right-click-corruption.md). PluginSDK 0.6.0 has no cursor service
// (BRODIABLO/Diablo#1428), so this reads two tables of the game's cursor code and swaps the hand's picture
// (common/armed_cursor.h). No hook. Its own part: if a game update moves the tables, the hand stays and the icon still shows.
#include "shard_corrupt.h"

#include "armed_cursor.h"
#include "log.h"
#include "part_registry.h"

#include <windows.h>

#include <cstdio>
#include <iterator>

namespace hotkeys::shard {
namespace {

namespace cursor = pd2rx::armed_cursor;
using sigscan::Entry;
using sigscan::Kind;

// 0x14e2a2, the cursor's frame update: the table of the ten cursor modes
Entry CursorModes {"CursorModes", "armedcursor", Kind::Rip, 3, 7, "48 8d 35 ?? ?? ?? ?? f3 0f 10 44 ce 08"};
// 0x14e062, where the cursor pictures are made: ten pictures of the aiming modes, by misc.txt spellicon. 0 is identify.
Entry AimPictures {"CursorAimPictures", "armedcursor", Kind::Rip, 3, 7,
                   "48 8d 1d ?? ?? ?? ?? f2 0f 10 7c 24 60 49 8b fd be 0a 00 00 00 48 83 3b 00"};
sigscan::Entry* const Uses[] = {&CursorModes, &AimPictures};

cursor::Mode* g_modes = nullptr;
const uint64_t* g_identify = nullptr;
cursor::Swap g_swap;  // UI thread
bool g_on = false;

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	sigscan::Resolve(Uses, std::size(Uses), context->exeBase, nullptr, 0);
	if (CursorModes.state != sigscan::State::Ok || AimPictures.state != sigscan::State::Ok) {
		std::snprintf(report, size, "FAILED (the game's cursor tables were not found; an armed material keeps the normal hand)");
		return;
	}
	g_modes = reinterpret_cast<cursor::Mode*>(CursorModes.address);
	g_identify = reinterpret_cast<const uint64_t*>(AimPictures.address);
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
