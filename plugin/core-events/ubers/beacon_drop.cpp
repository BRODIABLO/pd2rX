// pd2rX: the Beacon of Hope's Hell Baal drop and pickup block (BRODIABLO/Diablo#913, Vincent's rule of 2026-12-12 and his
// decision that it includes the shared stash; common/beacon.h). Hell Baal drops one Beacon of Hope when at least one player
// in the game holds none, in single player and TCP/IP alike, and a player who holds one anywhere cannot pick one up.
//
// The drop's trigger is the SDK's monster-death listener (as key_drops.cpp), on the server thread after D2R's own drop.
// The pickup block wraps the server's client command 0x16 (pick up from the ground) through NetworkService, on the host
// game thread, and drops the command for a holder: the item stays on the ground. The unique's carry1 still refuses a
// second Beacon in the inventory (uniqueitems.txt).
//
// No SDK service lists a remote player's items or the shared tabs (InventoryService enumerates the local player only), so
// the holder test walks the engine's lists with signature-resolved functions (d2r::sig, each checked at install): the
// player's own item list, then each page owner the player's inventory lists at +0x68 (beacon.h ForEachPageOwner). A page
// owner is read only when it is a unit with the sharedstash (186) or advancedstash (209) state; any other node marks the
// player's tabs unread, which earns no drop and blocks no pickup. Each death logs one line per player and one verdict line;
// each refused pickup logs one line.
#include "beacon_drop.h"

#include "beacon.h"
#include "host_game.h"
#include "log.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace beacon = pd2rx::beacon;
namespace net = D2RL::Network;

constexpr int32_t QualityUnique = 7;
constexpr int MaxPlayers = 8;
constexpr int MaxTabs = 16;                  // shared tabs logged one by one; more are summed into the last
constexpr int32_t SharedStashState = 186;    // states.txt sharedstash
constexpr int32_t AdvancedStashState = 209;  // states.txt advancedstash
constexpr int32_t UnitPlayer = 0, UnitItem = 4;

std::atomic<uint32_t> g_kills {0};
std::atomic<uint32_t> g_drops {0};
std::atomic<uint32_t> g_pickupsRefused {0};
std::atomic<uint32_t> g_lastRefused {0};  // the last refused item id, so a client's retries log once
bool g_ready = false;

sigscan::Entry* const Sigs[] = {&d2r::sig::UnitInventory, &d2r::sig::InventoryFirstItem, &d2r::sig::InventoryNextItem,
                                &d2r::sig::ItemCode,      &d2r::sig::ItemPage,           &d2r::sig::UnitHasState,
                                &d2r::sig::FindUnit,      &d2r::sig::ClientUnit,         &d2r::sig::GameKey,
                                &d2r::sig::GameById,      &d2r::sig::ItemRowByCode,      &d2r::sig::DropItemAt};

struct Holdings {
	int items = 0;
	int own = 0;                   // Beacons in the player's own item list
	int pages[8] = {};             // own list by ItemPage 0..6, 7 for anything else
	int tabs = 0;                  // shared tabs seen
	int shared[MaxTabs] = {};      // Beacons per shared tab
	int advanced = 0;              // Beacons in the RotW advanced stash
	bool unread = false;           // a page owner could not be verified

	auto Total() const noexcept -> int {
		int n = own + advanced;
		for (const int s : shared) {
			n += s;
		}
		return n;
	}
};

auto Inventory(Unit* unit) noexcept -> const uint8_t* {
	return d2r::Engine<const uint8_t* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(unit, __FILE__, __LINE__);
}

// Beacons in one unit's item list; `items` and `pages` count every item when given
auto CountBeacons(Unit* unit, int* items, int* pages) noexcept -> int {
	const uint8_t* inventory = Inventory(unit);
	if (inventory == nullptr) {
		return 0;
	}
	const auto first = d2r::Engine<Unit* (*)(const uint8_t*) noexcept>(d2r::sig::InventoryFirstItem);
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
	const auto code = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode);
	const auto page = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage);
	int beacons = 0, guard = 0;
	for (Unit* item = first(inventory); item != nullptr && guard < 4096; item = next(item), ++guard) {
		if (items != nullptr) {
			++*items;
		}
		if (pages != nullptr) {
			const uint8_t p = page(item);
			++pages[p < 7 ? p : 7];
		}
		beacons += code(item) == beacon::Code ? 1 : 0;
	}
	return beacons;
}

auto Read(Game* game, Unit* player) noexcept -> Holdings {
	Holdings h;
	h.own = CountBeacons(player, &h.items, h.pages);
	const auto find = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit);
	const auto hasState = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState);
	const int nodes = beacon::ForEachPageOwner(Inventory(player), [&](const beacon::PageOwner& node) noexcept {
		Unit* owner = node.id != 0 ? find(game, UnitPlayer, node.id) : nullptr;
		const int32_t state = node.advanced ? AdvancedStashState : SharedStashState;
		if (owner == nullptr || owner == player || hasState(owner, state) == 0) {
			h.unread = true;
			return;
		}
		const int beacons = CountBeacons(owner, nullptr, nullptr);
		if (node.advanced) {
			h.advanced += beacons;
		} else {
			h.shared[h.tabs < MaxTabs ? h.tabs : MaxTabs - 1] += beacons;
			++h.tabs;
		}
	});
	h.unread = h.unread || nodes < 0;
	return h;
}

auto PlayerId(Unit* player) noexcept -> uint32_t {
	return At<uint32_t>(player, d2r::rva::UnitIdField);
}

void LogHoldings(Unit* player, const Holdings& h) noexcept {
	char tabs[MaxTabs * 4 + 8] = {};
	int at = 0;
	for (int t = 0; t < (h.tabs < MaxTabs ? h.tabs : MaxTabs) && at < static_cast<int>(sizeof tabs) - 4; ++t) {
		at += std::snprintf(tabs + at, sizeof tabs - at, t == 0 ? "%d" : " %d", h.shared[t]);
	}
	plog::Info("beacon drop: player %u holds %d Beacon(s): own list %d in %d items (pages 0:%d 1:%d 2:%d 3:%d 4:%d 5:%d 6:%d "
	           "other:%d), shared tabs %d [%s], advanced stash %d%s",
	           PlayerId(player), h.Total(), h.own, h.items, h.pages[0], h.pages[1], h.pages[2], h.pages[3], h.pages[4],
	           h.pages[5], h.pages[6], h.pages[7], h.tabs, tabs, h.advanced, h.unread ? ", tabs UNREAD" : "");
}

void OnMonsterDeath(const D2RL::PluginContext* context, const D2RL::Lifecycle::MonsterDeathEvent* event,
                    void* userData) noexcept {
	using namespace d2r::rva;
	(void)context;
	(void)userData;
	if (!g_ready || event == nullptr || event->monster.type != D2RL::Lifecycle::UnitType::Monster || event->gameId > 0xffff ||
	    event->difficulty != beacon::Hell) {
		return;
	}
	const auto id = static_cast<uint16_t>(event->gameId);
	const uint64_t key = d2r::Engine<uint64_t (*)(uint16_t) noexcept>(d2r::sig::GameKey)(id);
	Game* game = key != 0 ? d2r::Engine<Game* (*)(uint64_t) noexcept>(d2r::sig::GameById)(key) : nullptr;
	if (game == nullptr || At<uint16_t>(game, GameIdField) != id) {
		return;
	}
	Unit* monster = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 1, event->monster.id);
	if (monster == nullptr || !beacon::IsHellBaal(At<int32_t>(monster, UnitClassId), event->difficulty)) {
		return;
	}
	g_kills.fetch_add(1, std::memory_order_relaxed);
	int players = 0, holders = 0, unread = 0;
	for (auto* client = At<uint8_t*>(game, GameClients); client != nullptr && players < MaxPlayers;
	     client = At<uint8_t*>(client, ClientNext)) {
		Unit* player = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0);
		if (player == nullptr) {
			continue;
		}
		const Holdings h = Read(game, player);
		++players;
		holders += h.Total() > 0 ? 1 : 0;
		unread += h.Total() == 0 && h.unread ? 1 : 0;
		LogHoldings(player, h);
	}
	if (!beacon::ShouldDrop(players, holders, unread)) {
		plog::Info("beacon drop: Hell Baal died, %d player(s), %d hold a Beacon, %d unread: no drop", players, holders, unread);
		return;
	}
	const uint8_t dataFlag = static_cast<uint8_t>(d2r::DataFlag(game));
	const int32_t row = d2r::Engine<int32_t (*)(uint8_t, uint32_t) noexcept>(d2r::sig::ItemRowByCode)(dataFlag, beacon::Code);
	if (row < 0) {
		plog::Warn("beacon drop: no item \"boh\": no drop");
		return;
	}
	void* item = d2r::Engine<void* (*)(Game*, Unit*, int32_t, int32_t, int32_t, uint32_t) noexcept>(d2r::sig::DropItemAt)(
		game, monster, row, QualityUnique, beacon::UniqueId + 1, 0);
	if (item != nullptr) {
		g_drops.fetch_add(1, std::memory_order_relaxed);
	}
	plog::Info("beacon drop: Hell Baal died, %d player(s), %d hold a Beacon, %d unread: %s", players, holders, unread,
	           item != nullptr ? "dropped a Beacon of Hope" : "DROP FAILED");
}

// The sender's player unit on the host game: the client with the command's id, or the only client offline
auto Sender(Game* game, uint32_t clientId) noexcept -> Unit* {
	auto* client = At<uint8_t*>(game, d2r::rva::GameClients);
	const auto unitOf = [](uint8_t* c) noexcept {
		return d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(c, 0);
	};
	if (clientId == net::InvalidClientCommandClientId) {
		return client != nullptr && At<uint8_t*>(client, d2r::rva::ClientNext) == nullptr ? unitOf(client) : nullptr;
	}
	for (int n = 0; client != nullptr && n < MaxPlayers; client = At<uint8_t*>(client, d2r::rva::ClientNext), ++n) {
		if (At<uint32_t>(client, 0) == clientId) {
			return unitOf(client);
		}
	}
	return nullptr;
}

auto OnPickup(const D2RL::PluginContext*, const net::ClientCommandRequest* request, void*) noexcept -> net::ClientCommandOutcome {
	uint32_t itemId = 0;
	Game* game = g_ready && request != nullptr && beacon::PickupItemId(request->bytes, request->size, &itemId)
	                 ? d2r::FindHostGame().game
	                 : nullptr;
	Unit* item = game != nullptr ? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitItem, itemId)
	                             : nullptr;
	if (item != nullptr && d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item) == beacon::Code) {
		Unit* player = Sender(game, request->clientId);
		const Holdings h = player != nullptr ? Read(game, player) : Holdings {};
		if (player != nullptr && beacon::ShouldRefusePickup(beacon::Code, h.Total())) {
			g_pickupsRefused.fetch_add(1, std::memory_order_relaxed);
			if (g_lastRefused.exchange(itemId) != itemId) {
				plog::Info("beacon pickup: player %u refused Beacon %u: holds %d (own list %d, shared tabs %d, advanced stash %d)",
				           PlayerId(player), itemId, h.Total(), h.own, h.Total() - h.own - h.advanced, h.advanced);
			}
			return net::ClientCommandOutcome::Done;
		}
		plog::Info("beacon pickup: player %u may pick up Beacon %u (holds %d%s)", player != nullptr ? PlayerId(player) : 0, itemId,
		           h.Total(), player == nullptr ? ", sender not found" : h.unread ? ", tabs UNREAD" : "");
	}
	request->callNext(request);
	return net::ClientCommandOutcome::PassThrough;
}

auto InstallPickupBlock(const D2RL::PluginContext* context) noexcept -> const char* {
	const D2RL::NetworkService* network = nullptr;
	if (context->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceWrapClientCommandFieldEnd)) {
		return "no client command wrappers";
	}
	const net::ClientCommandWrapperRegistration wrap {
		.structSize = net::ClientCommandWrapperRegistrationSize, .opcode = beacon::PickupOpcode, .callback = OnPickup};
	net::ClientCommandWrapperHandle handle = net::InvalidClientCommandWrapperHandle;
	return network->wrapClientCommand(context, &wrap, &handle) == net::Result::Success ? nullptr : "0x16 not wrapped";
}

}  // namespace

auto InstallBeaconDrop(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	for (const sigscan::Entry* e : Sigs) {
		if (e->state != sigscan::State::Ok) {
			std::snprintf(report, reportSize, "off: signature %s %s", e->name, sigscan::StateText(e->state));
			return 0;
		}
	}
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
	g_ready = true;
	const char* pickup = InstallPickupBlock(context);
	plog::Info("beacon: drop rule on; pickup block %s", pickup == nullptr ? "on (client command 0x16)" : pickup);
	std::snprintf(report, reportSize, "Hell Baal drops a Beacon of Hope while a player holds none; pickup block %s",
	              pickup == nullptr ? "on" : pickup);
	return 1;
}

auto BeaconDropCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "beacon drop: %u Hell Baal kills, %u Beacons dropped, %u pickups refused", g_kills.load(),
	              g_drops.load(), g_pickupsRefused.load());
}
