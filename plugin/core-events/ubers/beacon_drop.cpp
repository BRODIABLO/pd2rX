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
// player's tabs unread, which earns no drop and blocks no pickup. Deaths and pickups write no log line (no per-event disk
// logging, #2101): they count, and the core-events status command prints the counters with the last verdict and the last
// per-source Beacon counts; a game check reads them from that reply before and after each action.
#include "beacon_drop.h"

#include "beacon.h"
#include "host_game.h"
#include "log.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>

#include <atomic>
#include <cstdio>
#include <iterator>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace beacon = pd2rx::beacon;
namespace net = D2RL::Network;

constexpr int32_t QualityUnique = 7;
constexpr int MaxPlayers = 8;
constexpr int32_t SharedStashState = 186;    // states.txt sharedstash
constexpr int32_t AdvancedStashState = 209;  // states.txt advancedstash
constexpr int32_t UnitPlayer = 0, UnitItem = 4;

// The status command's counters (the game check's proof; no event logs)
enum Verdict : uint32_t { None, Dropped, NoDrop, DropFailed, Refused, Allowed, NoSender };
constexpr const char* VerdictNames[] = {"none", "drop", "no drop", "DROP FAILED", "pickup refused", "pickup allowed",
                                        "pickup allowed (sender not found)"};

std::atomic<uint32_t> g_kills {0};           // Hell Baal kills judged
std::atomic<uint32_t> g_drops {0};
std::atomic<uint32_t> g_noDrops {0};
std::atomic<uint32_t> g_unreadPlayers {0};   // players judged with unread tabs and no Beacon found, over all kills
std::atomic<uint32_t> g_pickupsRefused {0};
std::atomic<uint32_t> g_pickupsAllowed {0};
std::atomic<uint32_t> g_lastVerdict {None};  // the last kill or Beacon pickup judged
std::atomic<int32_t> g_lastPlayers {0}, g_lastHolders {0}, g_lastUnread {0};
std::atomic<int32_t> g_lastOwn {0}, g_lastShared {0}, g_lastAdvanced {0}, g_lastTabs {0};  // summed over the players judged
std::atomic<bool> g_noRowLogged {false};
bool g_ready = false;

sigscan::Entry* const Sigs[] = {&d2r::sig::UnitInventory, &d2r::sig::InventoryFirstItem, &d2r::sig::InventoryNextItem,
                                &d2r::sig::ItemCode,      &d2r::sig::UnitHasState,
                                &d2r::sig::FindUnit,      &d2r::sig::ClientUnit,         &d2r::sig::GameKey,
                                &d2r::sig::GameById,      &d2r::sig::ItemRowByCode,      &d2r::sig::DropItemAt};

struct Holdings {
	int own = 0;          // Beacons in the player's own item list (inventory, cube, personal stash, equipped)
	int tabs = 0;         // shared tabs seen
	int shared = 0;       // Beacons in the shared tabs
	int advanced = 0;     // Beacons in the RotW advanced stash
	bool unread = false;  // a page owner could not be verified

	auto Total() const noexcept -> int { return own + shared + advanced; }
};

auto Inventory(Unit* unit) noexcept -> const uint8_t* {
	return d2r::Engine<const uint8_t* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(unit, __FILE__, __LINE__);
}

// Beacons in one unit's item list
auto CountBeacons(Unit* unit) noexcept -> int {
	const uint8_t* inventory = Inventory(unit);
	if (inventory == nullptr) {
		return 0;
	}
	const auto first = d2r::Engine<Unit* (*)(const uint8_t*) noexcept>(d2r::sig::InventoryFirstItem);
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
	const auto code = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode);
	int beacons = 0, guard = 0;
	for (Unit* item = first(inventory); item != nullptr && guard < 4096; item = next(item), ++guard) {
		beacons += code(item) == beacon::Code ? 1 : 0;
	}
	return beacons;
}

auto Read(Game* game, Unit* player) noexcept -> Holdings {
	Holdings h;
	h.own = CountBeacons(player);
	const auto find = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit);
	const auto hasState = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState);
	const int nodes = beacon::ForEachPageOwner(Inventory(player), [&](const beacon::PageOwner& node) noexcept {
		Unit* owner = node.id != 0 ? find(game, UnitPlayer, node.id) : nullptr;
		const int32_t state = node.advanced ? AdvancedStashState : SharedStashState;
		if (owner == nullptr || owner == player || hasState(owner, state) == 0) {
			h.unread = true;
			return;
		}
		const int beacons = CountBeacons(owner);
		if (node.advanced) {
			h.advanced += beacons;
		} else {
			h.shared += beacons;
			++h.tabs;
		}
	});
	h.unread = h.unread || nodes < 0;
	return h;
}

// Keeps the last judgement for the status command: its verdict, the players judged and their Beacons by source
void Record(Verdict verdict, int players, int holders, int unread, const Holdings& sum) noexcept {
	g_lastPlayers.store(players, std::memory_order_relaxed);
	g_lastHolders.store(holders, std::memory_order_relaxed);
	g_lastUnread.store(unread, std::memory_order_relaxed);
	g_lastOwn.store(sum.own, std::memory_order_relaxed);
	g_lastShared.store(sum.shared, std::memory_order_relaxed);
	g_lastAdvanced.store(sum.advanced, std::memory_order_relaxed);
	g_lastTabs.store(sum.tabs, std::memory_order_relaxed);
	g_lastVerdict.store(verdict, std::memory_order_relaxed);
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
	Holdings sum;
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
		sum.own += h.own;
		sum.shared += h.shared;
		sum.advanced += h.advanced;
		sum.tabs += h.tabs;
	}
	g_unreadPlayers.fetch_add(static_cast<uint32_t>(unread), std::memory_order_relaxed);
	if (!beacon::ShouldDrop(players, holders, unread)) {
		g_noDrops.fetch_add(1, std::memory_order_relaxed);
		Record(NoDrop, players, holders, unread, sum);
		return;
	}
	const uint8_t dataFlag = static_cast<uint8_t>(d2r::DataFlag(game));
	const int32_t row = d2r::Engine<int32_t (*)(uint8_t, uint32_t) noexcept>(d2r::sig::ItemRowByCode)(dataFlag, beacon::Code);
	void* item = row < 0 ? nullptr
	                     : d2r::Engine<void* (*)(Game*, Unit*, int32_t, int32_t, int32_t, uint32_t) noexcept>(d2r::sig::DropItemAt)(
	                           game, monster, row, QualityUnique, beacon::UniqueId + 1, 0);
	if (row < 0 && !g_noRowLogged.exchange(true)) {
		plog::Warn("beacon drop: no item \"boh\": no drop");  // once: a data defect, not an event
	}
	if (item != nullptr) {
		g_drops.fetch_add(1, std::memory_order_relaxed);
	}
	Record(item != nullptr ? Dropped : DropFailed, players, holders, unread, sum);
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
		const int holders = h.Total() > 0 ? 1 : 0, unread = h.Total() == 0 && h.unread ? 1 : 0;
		if (player != nullptr && beacon::ShouldRefusePickup(beacon::Code, h.Total())) {
			g_pickupsRefused.fetch_add(1, std::memory_order_relaxed);  // a client's retries count too
			Record(Refused, 1, holders, unread, h);
			return net::ClientCommandOutcome::Done;
		}
		g_pickupsAllowed.fetch_add(1, std::memory_order_relaxed);
		Record(player != nullptr ? Allowed : NoSender, player != nullptr ? 1 : 0, holders, unread, h);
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
	const uint32_t verdict = g_lastVerdict.load();
	std::snprintf(out, size,
	              "beacon drop: %u Hell Baal kills judged, %u drops, %u no-drops, %u unread players; pickups %u refused, %u allowed; "
	              "last: %s (%d player(s), %d holder(s), %d unread; Beacons own list %d, shared tabs %d in %d tab(s), advanced stash %d)",
	              g_kills.load(), g_drops.load(), g_noDrops.load(), g_unreadPlayers.load(), g_pickupsRefused.load(),
	              g_pickupsAllowed.load(), VerdictNames[verdict < std::size(VerdictNames) ? verdict : 0], g_lastPlayers.load(),
	              g_lastHolders.load(), g_lastUnread.load(), g_lastOwn.load(), g_lastShared.load(), g_lastTabs.load(),
	              g_lastAdvanced.load());
}
