// The Temple of the Triune's chests, and Bitter Depths' vault chests (BRODIABLO/Diablo#2209, placed by
// tools/map_objects.py) (ProjectDiablo.dll 0x103a94b0, read for #438; 0x103a9520 has no level test). PD2 wraps the
// chest operate (OperateFn 4): for its LucionChest (object 623) in mode 0 it plays the chest sound, sets mode 1,
// drops LucionChestLow (at most 3 items) and LucionChestHigh (at most 2 + tier: 2, 3 or 4; tier 0 off the Temple) at
// the item level of the player's area, and opens on event 1 after the open frames. D2R's own chest roll never runs for
// it. Any other chest runs D2R's operate.
//
// The World service's operate decision runs this for the LucionChest row only (object_functions.h, Intercept): every other
// chest stays wholly stock, and the row keeps OperateFn 4, by which Auto Interact knows a chest. The sound, the item level and the TC drop are engine calls.
// shortcut: PD2 also calls a D2Common function on the player first (0x10309650, ordinal 10331, not identified) and
// clears bit 2 of the chest's 1.13c unit flags; D2R's chest is unselectable from mode 1 on anyway. Port both if the
// opened chest ever acts differently from PD2's.
#include "lucion_chests.h"

#include "../core-rules/sdk_functions/object_functions.h"
#include "pd2_engine.h"
#include "placements.h"
#include "log.h"
#include "log_once.h"

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t LucionChest = 623;      // objects.txt row (pinned by test_object_ids)
constexpr uint32_t TierKey = 0x55425254;  // 'UBRT', as map_open.cpp
constexpr int LowMax = 3;

// The uber tier that counts for a chest. PD2's Tomb event resets it (0x1037071d), so its Bitter Depths vault is tier 0
// after any uber of the same game; only the Temple's level (`temple`) reads the counter (BRODIABLO/Diablo#2209).
constexpr auto ChestTier(int32_t level, int32_t temple, int32_t counter) noexcept -> int32_t {
	return level == temple ? counter : 0;
}
static_assert(ChestTier(228, 228, 2) == 2 && ChestTier(220, 228, 2) == 0 && ChestTier(220, 228, 1) == 0);

// PD2: the High TC's cap is 3 at tier 1, 4 at tier 2, else 2
constexpr auto HighMax(int32_t tier) noexcept -> int {
	return tier == 1 ? 3 : tier == 2 ? 4 : 2;
}
static_assert(HighMax(0) == 2 && HighMax(1) == 3 && HighMax(2) == 4 && HighMax(3) == 2);

std::atomic<uint32_t> g_opened {0};
std::atomic<uint32_t> g_items {0};

// One TC drop by the chest; `max` caps its items, as PD2 passes it (the drop resets the count each call)
auto Drop(Game* game, Unit* chest, Unit* player, const char* name, int32_t ilvl, int32_t max) noexcept -> int32_t {
	using namespace d2r::rva;
	const uint8_t dataFlag = static_cast<uint8_t>(d2r::DataFlag(game));
	const uint8_t* tables = d2r::Engine<const uint8_t* (*)(uint8_t) noexcept>(d2r::sig::DataTables)(dataFlag);
	const int32_t index = tables != nullptr ? d2r::Engine<int32_t (*)(void*, const char*, int32_t) noexcept>(d2r::sig::TcIndexByName)(
												  At<void*>(tables, TablesTcNames), name, 0)
	                                        : 0;
	const uint8_t* tc = index > 0 ? d2r::Engine<const uint8_t* (*)(uint8_t, uint16_t, int32_t) noexcept>(d2r::sig::TcRecord)(
										dataFlag, static_cast<uint16_t>(index), 0)
	                              : nullptr;
	if (tc == nullptr) {
		plog::Warn("temple: no TC \"%s\"", name);
		return 0;
	}
	Unit* items[6] = {};
	int32_t count = 0;
	d2r::Engine<void (*)(Game*, Unit*, Unit*, const uint8_t*, int32_t, int32_t, int32_t, Unit**, int32_t*, int32_t) noexcept>(
		d2r::sig::TcDrop)(game, chest, player, tc, 0, ilvl, 0, items, &count, max);
	return count;
}

auto OperateTempleChest(ObjectOperate* args) noexcept -> int32_t {
	using namespace d2r::rva;
	Game* game = args->game;
	Unit* chest = args->object;
	Unit* player = args->player;
	if (At<int32_t>(chest, UnitMode) != 0) {
		return 1;
	}
	d2r::Engine<void (*)(Unit*, int32_t, Unit*) noexcept>(d2r::sig::ClientMessage)(player, SoundChestOpen, player);
	if (void* client = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::PlayerClient)(player); client != nullptr) {
		d2r::Engine<void (*)(Unit*, void*) noexcept>(d2r::sig::SoundPacket)(player, client);
	}
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetObjectMode)(chest, 1);
	// PD2's item level is 1.13c's for a new item by the player: its area's monster level, as D2R's chest drop takes it
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(player);
	const int32_t level = room != nullptr ? d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) : 0;
	const auto ilvl = static_cast<int32_t>(d2r::Engine<uint64_t (*)(Game*, int32_t, uint8_t, bool) noexcept>(
		d2r::sig::AreaMonsterLevelFn)(game, level, At<uint8_t>(game, GameDifficulty), At<uint8_t>(game, GameDataFlag) != 1));
	uint32_t key = TierKey;
	const int32_t tier = ChestTier(level, placements::LevelOf("temple"),
	                               *d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
									   reinterpret_cast<uint8_t*>(game) + GameCounters, &key));
	const int32_t low = Drop(game, chest, player, "LucionChestLow", ilvl, LowMax);
	const int32_t high = Drop(game, chest, player, "LucionChestHigh", ilvl, HighMax(tier));
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ObjectRecord)(d2r::DataFlag(game),
	                                                                                                LucionChest);
	if (record != nullptr) {
		const int32_t open = At<int32_t>(game, GameFrame) + 1 + static_cast<int32_t>(At<uint32_t>(record, ObjOpenFrames) >> 8);
		d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::AddUnitEvent)(
			game, chest, UnitEventOpen, open, 0, 0, 0);
	}
	g_items.fetch_add(static_cast<uint32_t>(low + high), std::memory_order_relaxed);
	g_opened.fetch_add(1, std::memory_order_relaxed);
	static pd2::LogOnce once;  // one line per tier and item counts; the counters carry the rest
	if (once.First(pd2::Key(static_cast<uint32_t>(tier) + 1, static_cast<uint32_t>(low << 8 | high)))) {
		plog::Info("temple: chest %d opened, tier %d, item level %d, %d low and %d high items", LucionChest, tier, ilvl, low, high);
	}
	return 1;
}

}  // namespace

auto InstallLucionChests(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const bool on = object_functions::Intercept(context, "templeChest", LucionChest, OperateTempleChest);
	std::snprintf(report, reportSize, "chest operate of object %d%s", LucionChest, on ? "" : " FAILED (see the objects lines)");
	return on ? 1 : 0;
}

auto LucionChestsCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "temple: %u chests opened, %u items", g_opened.load(), g_items.load());
}
