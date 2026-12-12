// pd2rX: the Beacon of Hope's Hell Baal drop (BRODIABLO/Diablo#913, Vincent's rule of 2026-12-12; common/beacon.h). Hell
// Baal drops one Beacon of Hope when at least one player in the game holds none, in single player and TCP/IP alike.
// A holder cannot pick the dropped Beacon up: that is the unique's carry1 (uniqueitems.txt), which D2R checks on pickup.
//
// The trigger is the SDK's monster-death listener (as key_drops.cpp), on the server thread after D2R's own drop. No SDK
// service lists a remote player's items, so the holder test walks each client's player inventory through the engine
// (the toolkit's UnitInventory, InventoryFirstItem / InventoryNextItem, ItemCode, ItemPage) and the drop is D2R's own
// DropItemAt with the pinned unique. Each death logs one line per player and one verdict line.
#include "beacon_drop.h"

#include "beacon.h"
#include "log.h"

#include <D2RLPlugin/lifecycle_events.h>

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace beacon = pd2rx::beacon;

constexpr int32_t QualityUnique = 7;
constexpr int MaxPlayers = 8;

std::atomic<uint32_t> g_kills {0};
std::atomic<uint32_t> g_drops {0};

struct Holdings {
	int items = 0;
	int beacons = 0;
	int pages[8] = {};  // ItemPage values 0..6, 7 for anything else
};

auto Read(Unit* player) noexcept -> Holdings {
	using namespace d2r::rva;
	Holdings h;
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return h;
	}
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(InventoryNextItem);
	const auto code = d2r::Engine<uint32_t (*)(Unit*) noexcept>(ItemCode);
	const auto page = d2r::Engine<int32_t (*)(Unit*) noexcept>(ItemPage);
	int guard = 0;
	for (Unit* item = d2r::Engine<Unit* (*)(void*) noexcept>(InventoryFirstItem)(inventory); item != nullptr && guard < 4096;
	     item = next(item), ++guard) {
		++h.items;
		const int32_t p = page(item);
		++h.pages[p >= 0 && p < 7 ? p : 7];
		if (code(item) == beacon::Code) {
			++h.beacons;
		}
	}
	return h;
}

void OnMonsterDeath(const D2RL::PluginContext* context, const D2RL::Lifecycle::MonsterDeathEvent* event,
                    void* userData) noexcept {
	using namespace d2r::rva;
	(void)context;
	(void)userData;
	if (event == nullptr || event->monster.type != D2RL::Lifecycle::UnitType::Monster || event->gameId > 0xffff ||
	    event->difficulty != beacon::Hell) {
		return;
	}
	const auto id = static_cast<uint16_t>(event->gameId);
	const uint64_t key = d2r::Engine<uint64_t (*)(uint16_t) noexcept>(GameKey)(id);
	Game* game = key != 0 ? d2r::Engine<Game* (*)(uint64_t) noexcept>(GameById)(key) : nullptr;
	if (game == nullptr || At<uint16_t>(game, GameIdField) != id) {
		return;
	}
	Unit* monster = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(FindUnit)(game, 1, event->monster.id);
	if (monster == nullptr || !beacon::IsHellBaal(At<int32_t>(monster, UnitClassId), event->difficulty)) {
		return;
	}
	g_kills.fetch_add(1, std::memory_order_relaxed);
	int players = 0, holders = 0;
	for (auto* client = At<uint8_t*>(game, GameClients); client != nullptr && players < MaxPlayers;
	     client = At<uint8_t*>(client, ClientNext)) {
		Unit* player = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(ClientUnit)(client, 0);
		if (player == nullptr) {
			continue;
		}
		const Holdings h = Read(player);
		++players;
		holders += h.beacons > 0 ? 1 : 0;
		plog::Info("beacon drop: player %u holds %d Beacon(s) in %d items (pages 0:%d 1:%d 2:%d 3:%d 4:%d 5:%d 6:%d other:%d)",
		           At<uint32_t>(player, UnitIdField), h.beacons, h.items, h.pages[0], h.pages[1], h.pages[2], h.pages[3],
		           h.pages[4], h.pages[5], h.pages[6], h.pages[7]);
	}
	if (!beacon::ShouldDrop(players, holders)) {
		plog::Info("beacon drop: Hell Baal died, %d player(s), %d hold a Beacon: no drop", players, holders);
		return;
	}
	const uint8_t dataFlag = static_cast<uint8_t>(d2r::DataFlag(game));
	const int32_t row = d2r::Engine<int32_t (*)(uint8_t, uint32_t) noexcept>(ItemRowByCode)(dataFlag, beacon::Code);
	if (row < 0) {
		plog::Warn("beacon drop: no item \"boh\": no drop");
		return;
	}
	void* item = d2r::Engine<void* (*)(Game*, Unit*, int32_t, int32_t, int32_t, uint32_t) noexcept>(DropItemAt)(
		game, monster, row, QualityUnique, beacon::UniqueId + 1, 0);
	if (item != nullptr) {
		g_drops.fetch_add(1, std::memory_order_relaxed);
	}
	plog::Info("beacon drop: Hell Baal died, %d player(s), %d hold a Beacon: %s", players, holders,
	           item != nullptr ? "dropped a Beacon of Hope" : "DROP FAILED");
}

}  // namespace

auto InstallBeaconDrop(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		std::snprintf(report, reportSize, "off: no lifecycle service");
		return 0;
	}
	const D2RL::Lifecycle::MonsterDeathListener listener {
		.structSize = D2RL::Lifecycle::MonsterDeathListenerSize,
		.flags = 0,
		.callback = OnMonsterDeath,
		.userData = nullptr,
	};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (lifecycle->registerMonsterDeathListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		std::snprintf(report, reportSize, "off: monster-death listener refused");
		return 0;
	}
	std::snprintf(report, reportSize, "Hell Baal drops a Beacon of Hope while a player holds none");
	return 1;
}

auto BeaconDropCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "beacon drop: %u Hell Baal kills, %u Beacons dropped", g_kills.load(), g_drops.load());
}
