// pd2rX: the Beacon of Hope's Hell Baal drop and pickup block (BRODIABLO/Diablo#913, Vincent's rule of 2026-12-12 and his
// decision that it includes the shared stash; common/beacon.h). Hell Baal drops one Beacon of Hope when at least one player
// in the game holds none, in single player and TCP/IP alike, and a player who holds one anywhere cannot pick one up.
//
// Everything goes through the SDK (BRODIABLO/Diablo#1575). The drop's trigger is the monster-death listener, on the server
// thread after D2R's own drop; UnitService lists the players of the game and InventoryService each player's items, the
// shared stash tabs included, for the host and a TCP/IP client alike. A player whose list fails is unread, which earns no
// drop and blocks no pickup. ItemService makes the Beacon on free ground by the body. The pickup block wraps client command
// 0x16 (pick up from the ground), on the host game thread, and drops the command for a holder: the item stays on the
// ground. The unique's carry1 still refuses a second Beacon in the inventory (uniqueitems.txt). Deaths and pickups write no
// log line (no per-event disk logging, #2101): they count, and the core-events status command prints the counters with the
// last verdict and the last per-source Beacon counts; a game check reads them from that reply before and after each action.
#include "beacon_drop.h"

#include "beacon.h"
#include "log.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <atomic>
#include <cstdio>
#include <iterator>

namespace {

namespace beacon = pd2rx::beacon;
namespace inv = D2RL::Inventory;
namespace items = D2RL::Items;
namespace net = D2RL::Network;
namespace units = D2RL::Units;

constexpr int MaxPlayers = 8;
constexpr uint32_t LevelStat = 12;  // itemstatcost.txt level

const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::WorldService* g_world = nullptr;

// The status command's counters (the game check's proof; no event logs)
enum Verdict : uint32_t { None, Dropped, NoDrop, DropFailed, Refused, Allowed, NoSender };
constexpr const char* VerdictNames[] = {"none", "drop", "no drop", "DROP FAILED", "pickup refused", "pickup allowed",
                                        "pickup allowed (sender unknown)"};

std::atomic<uint32_t> g_kills {0};           // Hell Baal kills judged
std::atomic<uint32_t> g_drops {0};
std::atomic<uint32_t> g_noDrops {0};
std::atomic<uint32_t> g_unreadPlayers {0};   // players judged with unread items and no Beacon found, over all kills
std::atomic<uint32_t> g_pickupsRefused {0};
std::atomic<uint32_t> g_pickupsAllowed {0};
std::atomic<uint32_t> g_lastVerdict {None};  // the last kill or Beacon pickup judged
std::atomic<int32_t> g_lastPlayers {0}, g_lastHolders {0}, g_lastUnread {0};
std::atomic<int32_t> g_lastOwn {0}, g_lastShared {0}, g_lastAdvanced {0};  // summed over the players judged
std::atomic<bool> g_failLogged {false};
bool g_ready = false;

struct Holdings {
	int own = 0;          // Beacons outside the shared stash (inventory, Cube, personal stash, cursor)
	int shared = 0;       // Beacons in the shared tabs
	int advanced = 0;     // Beacons in the RotW advanced stash
	bool unread = false;  // the item list failed

	auto Total() const noexcept -> int { return own + shared + advanced; }
};

auto CountBeacon(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> inv::IterationAction {
	if (item->code == beacon::Code) {
		auto& h = *static_cast<Holdings*>(user);
		++(item->container == items::ItemContainer::SharedStash     ? h.shared
		   : item->container == items::ItemContainer::AdvancedStash ? h.advanced
		                                                            : h.own);
	}
	return inv::IterationAction::Continue;
}

auto Read(const D2RL::PluginContext* context, D2RL::PlayerHandle player) noexcept -> Holdings {
	Holdings h;
	h.unread = player == D2RL::InvalidPlayerHandle ||
	           g_inventory->forEachInventoryItem(context, player, nullptr, CountBeacon, &h) != inv::Result::Success;
	return h;
}

struct Players {
	units::PlayerInfo info[MaxPlayers];
	int count = 0;
};

auto AddPlayer(const D2RL::PluginContext*, const units::PlayerInfo* info, void* user) noexcept -> units::Visit {
	auto& all = *static_cast<Players*>(user);
	if ((info->flags & units::PlayerHasUnit) != 0) {
		all.info[all.count++] = *info;
	}
	return all.count < MaxPlayers ? units::Visit::Continue : units::Visit::Stop;
}

// `boh` has one unique row, so D2R's own roll always takes it (nolimit). Naming the row instead marks it as made in this
// game, and D2R's next roll of a Beacon then falls back to magic and asserts (Items.cpp:906).
// Makes the Beacon on free ground by the body, at the monster's level as a monster drop. `player` must stand in its area.
auto Drop(const D2RL::PluginContext* context, D2RL::UnitHandle monster, D2RL::PlayerHandle player) noexcept -> bool {
	units::UnitInfo body {.structSize = units::UnitInfoSize};
	int32_t level = 0;
	D2RL::World::Point spot {};
	auto status = items::Result::NotFound;
	if (g_units->getUnitInfo(context, monster, &body) == units::Result::Success &&
	    g_stats->readStat(context, monster, LevelStat, 0, D2RL::Stats::ValueKind::Effective, &level) == D2RL::Stats::Result::Success && level > 0) {
		const D2RL::World::Point at {static_cast<int32_t>(body.x), static_cast<int32_t>(body.y)};
		if (g_world->findFreeTile(context, body.levelId, &at, 1, &spot) == D2RL::World::Result::Success) {
			const items::ItemCreateSpec spec {
			    .structSize = items::ItemCreateSpecSize,
			    .code = beacon::Code,
			    .quality = items::Quality::Unique,
			    .qualityRecordId = items::RandomQualityRecord,
			    .itemLevel = static_cast<uint32_t>(level),
			    .seedMode = items::SeedMode::Random,
			    .quantity = items::DefaultValue,
			    .durability = items::DefaultValue,
			    .destination = {.structSize = items::ItemDestinationSize,
			                    .container = items::ItemContainer::Ground,
			                    .placement = items::Placement::Exact,
			                    .x = static_cast<uint32_t>(spot.x),
			                    .y = static_cast<uint32_t>(spot.y)}};
			D2RL::ItemHandle made = D2RL::InvalidItemHandle;
			status = g_items->createItem(context, player, &spec, &made);
		}
	}
	if (status != items::Result::Success && !g_failLogged.exchange(true)) {
		plog::Warn("beacon drop failed: item result %u, area %u, level %d", static_cast<uint32_t>(status), body.levelId, level);
	}
	return status == items::Result::Success;
}

// Keeps the last judgement for the status command: its verdict, the players judged and their Beacons by source
void Record(Verdict verdict, int players, int holders, int unread, const Holdings& sum) noexcept {
	g_lastPlayers.store(players, std::memory_order_relaxed);
	g_lastHolders.store(holders, std::memory_order_relaxed);
	g_lastUnread.store(unread, std::memory_order_relaxed);
	g_lastOwn.store(sum.own, std::memory_order_relaxed);
	g_lastShared.store(sum.shared, std::memory_order_relaxed);
	g_lastAdvanced.store(sum.advanced, std::memory_order_relaxed);
	g_lastVerdict.store(verdict, std::memory_order_relaxed);
}

void OnMonsterDeath(const D2RL::PluginContext* context, const D2RL::Lifecycle::MonsterDeathEvent* event,
                    void* userData) noexcept {
	(void)userData;
	if (!g_ready || event == nullptr || event->monster.type != D2RL::Lifecycle::UnitType::Monster ||
	    !beacon::IsHellBaal(static_cast<int32_t>(event->monster.classId), event->difficulty)) {
		return;
	}
	g_kills.fetch_add(1, std::memory_order_relaxed);
	D2RL::UnitHandle monster = D2RL::InvalidUnitHandle;
	Players all;
	g_units->handleFromIdentity(context, &event->monster, &monster);
	g_units->forEachPlayer(context, AddPlayer, &all, nullptr);
	int holders = 0, unread = 0;
	Holdings sum;
	D2RL::PlayerHandle nearby = D2RL::InvalidPlayerHandle;
	for (int i = 0; i < all.count; ++i) {
		const units::PlayerInfo& player = all.info[i];
		const Holdings h = Read(context, player.player);
		holders += h.Total() > 0 ? 1 : 0;
		unread += h.Total() == 0 && h.unread ? 1 : 0;
		sum.own += h.own;
		sum.shared += h.shared;
		sum.advanced += h.advanced;
		units::UnitInfo info {.structSize = units::UnitInfoSize};
		if (g_units->getUnitInfo(context, player.unit, &info) == units::Result::Success &&
		    static_cast<int32_t>(info.levelId) == event->levelId) {
			nearby = player.player;
		}
	}
	g_unreadPlayers.fetch_add(static_cast<uint32_t>(unread), std::memory_order_relaxed);
	if (!beacon::ShouldDrop(all.count, holders, unread)) {
		g_noDrops.fetch_add(1, std::memory_order_relaxed);
		Record(NoDrop, all.count, holders, unread, sum);
		return;
	}
	const bool dropped = Drop(context, monster, nearby);
	if (dropped) {
		g_drops.fetch_add(1, std::memory_order_relaxed);
	}
	Record(dropped ? Dropped : DropFailed, all.count, holders, unread, sum);
}

auto OnPickup(const D2RL::PluginContext* context, const net::ClientCommandRequest* request, void*) noexcept -> net::ClientCommandOutcome {
	uint32_t itemId = 0;
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	items::ItemInfo item {.structSize = items::ItemInfoSize};
	const bool pickup = g_ready && request != nullptr && beacon::PickupItemId(request->bytes, request->size, &itemId);
	const auto identity = units::Identity(D2RL::Lifecycle::UnitType::Item, itemId);
	if (pickup &&
	    g_units->handleFromIdentity(context, &identity, &unit) == units::Result::Success &&
	    g_items->getItemInfoForUnit(context, unit, &item) == items::Result::Success && item.code == beacon::Code) {
		const bool known = request->player != D2RL::InvalidPlayerHandle;
		const Holdings h = known ? Read(context, request->player) : Holdings {};
		const int holders = h.Total() > 0 ? 1 : 0, unread = h.Total() == 0 && h.unread ? 1 : 0;
		if (beacon::ShouldRefusePickup(beacon::Code, h.Total())) {
			g_pickupsRefused.fetch_add(1, std::memory_order_relaxed);  // a client's retries count too
			Record(Refused, 1, holders, unread, h);
			return net::ClientCommandOutcome::Done;
		}
		g_pickupsAllowed.fetch_add(1, std::memory_order_relaxed);
		Record(known ? Allowed : NoSender, known ? 1 : 0, holders, unread, h);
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
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	if (context->QueryService(&g_inventory) != Ok || !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize) ||
	    context->QueryService(&g_items) != Ok || !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceUnitReadsFieldEnd) ||
	    context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceReadStatFieldEnd) ||
	    context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceForEachPlayerFieldEnd) ||
	    context->QueryService(&g_world) != Ok || !D2RL::HasWorldServiceField(g_world, D2RL::WorldServiceFindFreeTileFieldEnd)) {
		std::snprintf(report, reportSize, "off: an inventory, item, stat, unit or world service is missing");
		return 0;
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
	              "last: %s (%d player(s), %d holder(s), %d unread; Beacons own list %d, shared tabs %d, advanced stash %d)",
	              g_kills.load(), g_drops.load(), g_noDrops.load(), g_unreadPlayers.load(), g_pickupsRefused.load(),
	              g_pickupsAllowed.load(), VerdictNames[verdict < std::size(VerdictNames) ? verdict : 0], g_lastPlayers.load(),
	              g_lastHolders.load(), g_lastUnread.load(), g_lastOwn.load(), g_lastShared.load(), g_lastAdvanced.load());
}
