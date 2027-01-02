// A guest's inventory, native quick move and shared pages behind the real watch, Route and Merge (#2191).
#include "../core-ui/stash_affinity_parts/cells.cpp"
#include "../core-ui/stash_affinity_parts/stacking.cpp"
#include "../core-ui/stash_affinity_parts/routing.cpp"
#include "../core-ui/stash_affinity_parts/watch.cpp"
#include "../core-ui/stash_affinity_parts/deposit_all.cpp"

#include <map>
#include <vector>

namespace stash_tabs {
auto HasPage(uint32_t) noexcept -> bool { return true; }
}

#include "../core-ui/stash_affinity_parts/withdrawal.cpp"

#include <algorithm>

namespace {
using namespace stash_affinity;
using namespace D2RL;
using Result = Items::Result;
constexpr PlayerHandle Guest = 21;
constexpr net::PeerHandle PeerId = 11;
items::ItemInfo bag, home;
std::vector<items::ItemInfo> page;  // maps in storage and in the backpack, handles from 100
std::map<D2RL::ItemHandle, int32_t> counts;  // a map stack's count, by handle
bool sameStats;          // two white maps read the same stats
D2RL::ItemHandle stuck;  // every move of this item is refused
int writes;              // item edits and destroys
int moves;
int32_t incoming, stored;
bool failReturn, wrong, failDestroy, failBorrow, failRead, failRest, retryReturn, failUndo, failQuantity;
bool inCommand, unavailable, twins;
bool cubeHeld;  // the Horadric Cube is in the inventory
int room = -1;  // free inventory cells; -1: any number
bool fullPersonal;  // the personal stash has no free cell
bool capped, failSet;  // editItem refuses a count past maxstack 50, as the loader does; setStat fails too
int statSets;
PlayerHandle resolvedGuest = Guest;
uint32_t refreshed;
uint32_t feedback;
int failures;
int quantityReads;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) ++failures;
}

auto Each(const PluginContext* ctx, PlayerHandle player, const Inventory::ItemFilter* filter,
          Inventory::ItemCallback callback, void* user) noexcept -> Inventory::Result {
	if (player == Guest) {
		if (cubeHeld && (filter->containerMask & items::ContainerBit(C::Inventory))) {
			const items::ItemInfo box {.handle = 3, .code = aff::Code("box"), .runtimeId = 3, .container = C::Inventory};
			callback(ctx, &box, user);
		}
		if (inCommand && filter == &StashOnly) return Inventory::Result::Success;
		if (filter == &StashOnly && std::exchange(failRead, false)) return Inventory::Result::Unavailable;
		for (const auto* item : {&bag, &home}) {
			if (item->code && (filter->containerMask & items::ContainerBit(item->container))) callback(ctx, item, user);
		}
		for (const auto& item : page) {
			if (filter->containerMask & items::ContainerBit(item.container)) callback(ctx, &item, user);
		}
	}
	return Inventory::Result::Success;
}

auto Transfer(const PluginContext*, const items::ExistingItemTransaction* tx, items::ExistingItemTransactionResult*) noexcept -> Result {
	wrong |= tx->player != Guest;
	const auto& op = tx->operations[0];
	++moves;
	auto& item = op.item >= 100 ? page[op.item - 100] : op.item == 1 ? bag : home;
	auto to = op.move.destination;
	if (op.item == stuck) return Result::Conflict;
	// A map takes a free cell of its page, or is refused
	if (to.container == C::SharedStash && pd2::mapstack::IsMapCode(item.code)) {
		const auto taken = [&](uint32_t x, uint32_t y) {
			for (const auto& other : page) {
				if (&other != &item && other.code && other.container == C::SharedStash && other.sharedStashPage == to.sharedStashPage &&
				    other.x == static_cast<int32_t>(x) && other.y == static_cast<int32_t>(y)) return true;
			}
			return false;
		};
		if (to.placement != items::Placement::Exact) {
			for (to.x = 0, to.y = 0; to.y < 10 && taken(to.x, to.y);) {
				if (++to.x == 10) to.x = 0, ++to.y;
			}
		}
		if (to.y >= 10 || taken(to.x, to.y)) return Result::Conflict;
	}
	if (failBorrow && to.container == C::Inventory) return Result::Conflict;
	if (fullPersonal && to.container == C::PersonalStash) return Result::Conflict;
	const bool enters = to.container == C::Inventory && item.container != C::Inventory;
	if (enters && room == 0) return Result::Conflict;
	if (op.item == 2 && to.container == C::SharedStash && (failReturn || std::exchange(retryReturn, false))) return Result::Conflict;
	if (room >= 0) room += item.container == C::Inventory && to.container != C::Inventory ? 1 : enters ? -1 : 0;
	item.container = to.container;
	item.sharedStashPage = to.sharedStashPage;
	item.x = static_cast<int32_t>(to.x);
	item.y = static_cast<int32_t>(to.y);
	return Result::Success;
}

void State(uint8_t tier, uint8_t base) {
	const uint8_t data[] = {0, tier, base};
	OnHostMessage(nullptr, g_channel, PeerId, MessageTabOpen, data, sizeof(data), nullptr);
}

void Prepare(uint32_t code, int32_t was, bool fail = false) {
	feedback = 0;
	failReturn = fail;
	incoming = 50;
	stored = was;
	bag = {};
	bag.handle = bag.runtimeId = 1;
	bag.code = code;
	bag.container = C::Inventory;
	home = {};
	if (was) {
		const auto cell = aff::HomeOf(code);
		home.handle = home.runtimeId = 2;
		home.code = code;
		home.container = C::SharedStash;
		home.sharedStashPage = cell.page;
		home.x = cell.column;
		home.y = cell.row;
	}
	UpdatePeers(1);
}

void Deposit(uint32_t code, int32_t was, bool fail = false) {
	Prepare(code, was, fail);
	bag.container = C::SharedStash;
	bag.sharedStashPage = 3;
	UpdatePeers(1);
}

void Direct(uint32_t code, uint32_t page, int32_t x, int32_t was) {
	Prepare(code, was);
	bag.x = x;
	g_viewPage = page;
	SendTabOpen(true);
	Check(SendGuestDeposit(bag.runtimeId, code, x, 0), "Ctrl request sent");
	Check(!feedback && bag.container == C::Inventory, "no predicted move or glow");
	UpdatePeers(1);
	Check(feedback == code, "host confirmed direct deposit");
	feedback = 0;
	UpdatePeers(1);
	Check(!feedback, "watch does not route a direct deposit twice");
}
}

// guest_slots.cpp has its own check (guest_slots_check.cpp)
void stash_affinity::detail::OnGuestSlot(uint16_t, const void*, uint32_t) noexcept {}
void stash_affinity::detail::ResetGuestSlots() noexcept {}

namespace inventory_lock {
auto GuestMoveAllowed(D2RL::PlayerHandle player, uint32_t, int32_t row) noexcept -> bool {
	return player == Guest && row < d2r::CharmFirstRow;
}
}

int main() {
	// The unit of an item has the item's handle. Set before the first count: Counts() keeps what it finds.
	static UnitService units {.serviceSize = sizeof(UnitService), .serviceVersion = UnitService::AbiVersion};
	units.handleFromItem = [](const PluginContext*, ItemHandle item, UnitHandle* unit) noexcept {
		*unit = item;
		return D2RL::Units::Result::Success;
	};
	static StatService stats {.serviceSize = sizeof(StatService), .serviceVersion = StatService::AbiVersion};
	stats.readStat = [](const PluginContext*, UnitHandle unit, uint32_t stat, uint32_t layer, D2RL::Stats::ValueKind,
	                    int32_t* value) noexcept {
		wrong |= stat != 70 || layer != 0;
		if (failQuantity) return D2RL::Stats::Result::NotFound;
		++quantityReads;
		*value = counts.contains(unit) ? counts[unit] : unit == 1 ? incoming : stored;
		return D2RL::Stats::Result::Success;
	};
	stats.setStat = [](const PluginContext*, UnitHandle unit, uint32_t stat, uint32_t layer, int32_t value) noexcept {
		wrong |= stat != 70 || layer != 0;
		if (!capped || failSet) return D2RL::Stats::Result::Unsupported;
		++statSets;
		(unit == 1 ? incoming : stored) = value;
		return D2RL::Stats::Result::Success;
	};
	static PluginApi api {.apiSize = PluginApiSize};
	api.queryService = [](const PluginContext*, ServiceId id, uint32_t, const void** found) noexcept {
		*found = id == UnitService::Id ? static_cast<const void*>(&units) : id == StatService::Id ? &stats : nullptr;
		return *found != nullptr ? ServiceQueryResult::Success : ServiceQueryResult::Unavailable;
	};
	static const PluginContext context {.contextSize = PluginContextSize, .api = &api};
	g_context = &context;
	InventoryService inventory {};
	inventory.forEachInventoryItem = Each;
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle player, ItemHandle* item) noexcept {
		if (player != Guest || !bag.code || bag.container != C::Cursor) return Inventory::Result::NotFound;
		*item = bag.handle;
		return Inventory::Result::Success;
	};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle*) noexcept { return Inventory::Result::NotFound; };
	g_inventory = &inventory;
	ItemService service {};
	service.executeExistingItemTransaction = Transfer;
	service.getItemInfo = [](const PluginContext*, ItemHandle id, items::ItemInfo* info) noexcept {
		*info = id >= 100 ? page[id - 100] : id == 1 ? bag : home;
		return info->code ? Result::Success : Result::Conflict;
	};
	service.editNativeItem = [](const PluginContext*, ItemHandle, items::NativeItemEditCallback, void*) noexcept {
		return sameStats ? Result::Success : Result::Conflict;  // the map stats: none are read here
	};
	service.editItem = [](const PluginContext*, PlayerHandle p, ItemHandle id, const items::ItemEdit* edit) noexcept {
		wrong |= p != Guest;
		++writes;
		if (counts.contains(id)) {
			counts[id] = static_cast<int32_t>(edit->quantity);
			return Result::Success;
		}
		if (capped && edit->quantity > 50) return Result::Unsupported;
		if (id == 2 && edit->quantity == 200 && std::exchange(failUndo, false)) return Result::Conflict;
		if (failRest && id == 1 && edit->quantity == 35) return Result::Conflict;
		if (id == 1 && edit->quantity == static_cast<uint32_t>(incoming)) refreshed = bag.runtimeId;
		(id == 1 ? incoming : stored) = static_cast<int32_t>(edit->quantity);
		return Result::Success;
	};
	service.destroyItem = [](const PluginContext*, PlayerHandle p, ItemHandle id, items::SocketedItemPolicy) noexcept {
		wrong |= p != Guest || (id != 1 && !counts.contains(id));
		++writes;
		if (failDestroy) return Result::Conflict;
		if (counts.contains(id)) {
			counts.erase(id);
			page[id - 100].code = 0;
			return Result::Success;
		}
		incoming = 0;
		bag.code = 0;
		return Result::Success;
	};
	g_items = &service;
	NetworkService network {};
	network.sendToHost = [](const PluginContext*, net::ChannelHandle channel, uint16_t id, const void* data, uint32_t size) noexcept {
		OnHostMessage(nullptr, channel, PeerId, id, data, size, nullptr);
		return net::Result::Success;
	};
	network.getPeerPlayer = [](const PluginContext*, net::ChannelHandle, net::PeerHandle peer, PlayerHandle* player) noexcept {
		if (inCommand || unavailable) return net::Result::Unavailable;
		*player = peer == PeerId || twins ? resolvedGuest : peer + 10;
		return net::Result::Success;
	};
	network.sendToClient = [](const PluginContext*, net::ChannelHandle, net::PeerHandle peer, uint16_t id,
	                          const void* data, uint32_t size) noexcept {
		if (id == pd2::peers::Probe) return net::Result::Success;  // the other listed guests are still here
		wrong |= peer != PeerId || id != MessageGlow || size != sizeof(feedback);
		std::memcpy(&feedback, data, sizeof(feedback));
		return net::Result::Success;
	};
	g_network = &network;
	ThreadService threads {};
	g_threads = &threads;
	// A server without a local player (#4174): a guest starts the watch, no LocalPlayerReady does
	static std::pair<Threads::Callback, void*> watch;
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback callback, void* user) noexcept {
		watch = {callback, user};
		return Threads::Result::Success;
	};
	const auto pass = [] {
		if (const auto [callback, user] = std::exchange(watch, {}); callback) callback(nullptr, user);
	};
	const auto deposit = [&] {
		feedback = 0;
		incoming = 50;
		stored = 0;
		home = {};
		bag = {.handle = 1, .code = aff::Code("irra"), .runtimeId = 1, .container = C::Inventory};
		pass();
		bag.container = C::SharedStash;
		bag.sharedStashPage = 3;
		pass();
		return bag.sharedStashPage == aff::MapsPage && feedback == bag.code;
	};
	State(1, 0);
	const uint8_t closed[] = {0, 1, 0};
	OnHostMessage(nullptr, g_channel, PeerId + 1, MessageTabOpen, closed, sizeof(closed), nullptr);
	Check(deposit(), "no local player: a guest's quick-move goes to its own tab");
	twins = true;
	Check(!deposit() && bag.sharedStashPage == 3, "a player handle that names two guests moves nothing");
	twins = false;
	watch = {};  // the loader drops the watch and tells nobody
	State(1, 0);
	Check(!watch.first, "a watch that may still run is not started twice");
	g_lastUpdate -= 5'001;
	State(1, 0);
	Check(deposit(), "a dropped watch starts again with the next tab message");
	static Threads::Result queued;
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback, void*) noexcept { return queued; };
	g_threads = &threads;
	for (auto result : {Threads::Result::Unavailable, Threads::Result::Success, Threads::Result::Busy, Threads::Result::Unavailable}) {
		queued = result;
		StartWatch(nullptr, nullptr, nullptr);
		g_connected = true;
		if (result == Threads::Result::Unavailable) continue;
		for (auto page : {aff::MapsPage, aff::BossingPage}) {
			g_viewPage = page;
			Check(!SendGuestDeposit(1, aff::Code("irra"), 0, 0) && !g_received, "connected local click stays off guest transport");
		}
	}
	g_shown = aff::BaseCode(0, 0);
	State(2, 1);
	State(2, 255);
	const uint8_t other[] = {1, 3, 0};
	OnHostMessage(nullptr, g_channel, PeerId + 1, MessageTabOpen, other, sizeof(other), nullptr);
	for (auto code : {aff::Code("irra"), aff::Code("dcbl")}) {
		const auto cell = aff::HomeOf(code);
		Deposit(code, 0);
		Check(bag.sharedStashPage == cell.page && bag.x == cell.column && bag.y == cell.row && feedback == code, "fixed cell");
		Deposit(code, 200);
		Check(stored == 250 && !incoming && home.container == C::SharedStash && feedback == code, "50 returns to 200");
		Deposit(code, 240);
		Check(stored == 255 && incoming == 35 && bag.container == C::Inventory && feedback == code, "partial top-up");
		Deposit(code, 255);
		Check(stored == 255 && incoming == 50 && bag.container == C::Inventory && !feedback, "full cell returns without glow");
		Deposit(code, 200, true);
		Check(stored == 250 && !incoming && home.container == C::Inventory && !feedback, "unpublished sum never flashes");
	}
	capped = true;
	Deposit(aff::Code("irra"), 200);
	Check(statSets == 1 && stored == 250 && !incoming && home.container == C::SharedStash && feedback == aff::Code("irra"),
	      "setStat sets a count editItem refuses");
	failSet = true;
	Deposit(aff::Code("irra"), 200);
	Check(statSets == 1 && stored == 200 && incoming == 50 && bag.code && home.container == C::SharedStash && !feedback,
	      "a failed setStat conserves the total");
	capped = failSet = false;
	const auto map = aff::BaseCode(1, 1);
	Deposit(map, 0);
	Check(bag.sharedStashPage == aff::MapsPage && aff::InMapView(bag.x, bag.y) && feedback == map, "guest selected base");
	Check(!wrong && g_shown == aff::BaseCode(0, 0) && !g_glow && g_peers[1].shown == aff::BaseCode(2, 0), "isolated views");
	g_connected = true;
	OnClientMessage(nullptr, g_channel, MessageGlow, &feedback, sizeof(feedback), nullptr);
	Check(g_glow == GlowMaps && g_mapGlow[1] == 2, "host feedback identifies tab, tier and base");
	State(3, 0);
	UpdatePeers(1);
	Check(bag.sharedStashPage == aff::StoragePage(1) && bag.y == 1, "base switch stores old view");
	g_want = aff::BaseCode(2, 3);
	Direct(aff::Code("irra"), aff::MapsPage, 0, 200);
	Check(stored == 250 && !incoming && home.sharedStashPage == aff::MapsPage, "Maps direct 200 + 50 from 0,0");
	Direct(aff::Code("dcbl"), aff::BossingPage, 2, 200);
	Check(stored == 250 && !incoming && home.sharedStashPage == aff::BossingPage, "Bossing direct 200 + 50 from 2,0");
	g_want = aff::BaseCode(0, 0);
	Direct(aff::Code("m12"), aff::MapsPage, 3, 0);
	Check(bag.sharedStashPage == aff::StoragePage(2) && bag.y == 3, "m12 tier III base 4");
	Direct(aff::Code("m02"), aff::MapsPage, 4, 0);
	Check(bag.sharedStashPage == aff::StoragePage(1) && bag.y == 0 && !wrong, "m02 tier II base 1");
	Prepare(aff::Code("irra"), 200);
	SendGuestDeposit(1, bag.code, 1, 0);
	UpdatePeers(1);
	SendGuestDeposit(2, bag.code, 0, 0);
	UpdatePeers(1);
	bag.y = 4;
	SendGuestDeposit(1, bag.code, 0, 4);
	UpdatePeers(1);
	bag.y = 0;
	SendGuestDeposit(1, bag.code, 0, 0);
	SendTabOpen(false);
	UpdatePeers(1);
	Check(!feedback && stored == 200 && incoming == 50 && bag.container == C::Inventory, "stale cell, ID, lock and close refuse");
	// Fixture08: the command sees no shared target and cannot resolve a peer.
	g_viewPage = aff::MapsPage;
	SendTabOpen(true);
	Prepare(aff::Code("irra"), 200);
	bag.container = C::Cursor;
	inCommand = true;
	Check(StackGuest(Guest, 1, 2, 0x00060001) && stored == 200 && incoming == 50, "consume 0x21 without wrapper inventory");
	inCommand = false;
	UpdatePeers(1);
	Check(stored == 250 && incoming == 0 && home.container == C::SharedStash, "scheduled peer sees guest 200 + 50");
	const auto drop = [](uint32_t target, uint32_t cell) {
		const bool consumed = StackGuest(Guest, 1, target, cell);
		if (g_peers[0].drop.cursor) UpdatePeers(1);
		return consumed;
	};
	for (auto code : {aff::Code("irra"), aff::Code("dcbl")}) {
		g_viewPage = aff::HomeOf(code).page;
		SendTabOpen(true);
		for (int32_t was : {200, 240, 255}) {
			Prepare(code, was);
			bag.container = C::Cursor;
			const auto cell = static_cast<uint32_t>(home.y << 16 | home.x);
			refreshed = 0;
			Check(drop(2, cell) && stored == (was == 200 ? 250 : 255) && stored + incoming == was + 50 &&
			      home.container == C::SharedStash && (!incoming || (bag.container == C::Cursor && refreshed == 1)),
			      "whole, partial and full hand drops conserve quantity and redraw the remainder");
		}
	}
	g_viewPage = aff::MapsPage;
	SendTabOpen(true);
	Prepare(aff::Code("irra"), 200);
	bag.container = C::Cursor;
	const auto cell = static_cast<uint32_t>(home.y << 16 | home.x);
	Check(!RefuseGuestPut(Guest, 1, aff::MapsPage, cell) && RefuseGuestPut(Guest, 1, aff::BossingPage, cell),
	      "shared placement checks sender view");
	const auto refused = [&](const char* reason, uint32_t target, uint32_t at) {
		refreshed = 0;
		Check(drop(target, at) && stored == 200 && incoming == 50 && refreshed == bag.runtimeId &&
		      home.container == C::SharedStash && bag.container == C::Cursor, reason);
	};
	refused("stale cell", 2, cell + 1);
	refused("missing target", 9, cell);
	refreshed = 0;
	StackGuest(Guest, 1, 2, cell);
	SendTabOpen(false);
	SendTabOpen(true);
	UpdatePeers(1);
	Check(stored == 200 && incoming == 50 && refreshed == 1, "closing and reopening invalidates the pending drop");
	refreshed = 0;
	StackGuest(Guest, 1, 2, cell);
	unavailable = true;
	UpdatePeers(1);
	unavailable = false;
	UpdatePeers(1);
	Check(stored == 200 && incoming == 50 && refreshed == 1, "missed peer resolution only retries the cursor refresh");
	StackGuest(Guest, 1, 2, cell);
	home.runtimeId = 3;
	UpdatePeers(1);
	Check(stored == 200 && incoming == 50, "replacement in the exact same cell cannot receive a queued drop");
	home.runtimeId = 2;
	refreshed = 0;
	StackGuest(Guest, 1, 2, cell);
	resolvedGuest = 99;
	UpdatePeers(1);
	resolvedGuest = Guest;
	UpdatePeers(1);
	Check(!refreshed && stored == 200 && incoming == 50, "different peer owner cannot inherit or replay the drop");
	const uint8_t switching[] = {1, 0, 0};
	OnHostMessage(nullptr, g_channel, PeerId, MessageTabOpen, switching, sizeof(switching), nullptr);
	refused("missing target during reserved tab switch refreshes cursor", 9, cell);
	home.sharedStashPage = 3;
	refreshed = 0;
	Check(!StackGuest(Guest, 1, 2, cell) && !refreshed, "known ordinary target stays native during switch");
	SendTabOpen(false);
	Check(!StackGuest(Guest, 1, 9, cell) && !refreshed, "ordinary view leaves missing target to native handling");
	home.sharedStashPage = aff::MapsPage;
	const uint8_t changingBase[] = {aff::MapsPage, 2, 1};
	OnHostMessage(nullptr, g_channel, PeerId, MessageTabOpen, changingBase, sizeof(changingBase), nullptr);
	refused("missing target during base swap refreshes cursor", 9, cell);
	refused("pending base cannot merge", 2, cell);
	SendTabOpen(true);
	bag.runtimeId = 8;
	refused("busy cursor is republished", 2, cell);
	bag.runtimeId = 1;
	bag.code = aff::Code("dcbl");
	refused("reused id with different code", 2, cell);
	bag.code = home.code;
	failRead = true;
	refused("failed stash read", 2, cell);
	failBorrow = true;
	refused("full backpack", 2, cell);
	failBorrow = false;
	failDestroy = failUndo = true;
	refused("destroy failure rolls back the sum", 2, cell);
	failDestroy = false;
	failRest = true;
	stored = 240;
	drop(2, cell);
	Check(stored == 240 && incoming == 50 && home.container == C::SharedStash, "failed remainder edit rolls back");
	failRest = false;
	stored = 200;
	g_viewPage = aff::BossingPage;
	SendTabOpen(true);
	refused("changed view", 2, cell);
	g_viewPage = aff::MapsPage;
	SendTabOpen(true);
	retryReturn = true;
	Check(drop(2, cell) && home.container == C::SharedStash && !retryReturn && stored == 250 && !incoming && !wrong, "retry commits once for the sender");
	Prepare(aff::Code("irra"), 200);
	for (const auto source : {C::Cube, C::Belt}) {
		bag.container = source;
		refreshed = 0;
		ResendCursor(Guest, 1);
		Check(refreshed == 1 && incoming == 50 && bag.container == source, "republish non-backpack source in place");
	}
	bag.container = C::Cursor;
	home.x = 9;
	g_updates = TidyEvery;
	UpdatePeers(1);
	Check(home.x == 9, "guest tidy defers while holding an item");
	bag.container = C::Inventory;
	UpdatePeers(1);
	Check(home.x == aff::HomeOf(home.code).column && !wrong, "guest tidy recovers the misplaced stack");
	g_viewPage = 0;
	Check(!SendGuestDeposit(1, bag.code, 0, 0), "Personal keeps native routing");
	feedback = 0;
	bag.container = C::Inventory;
	UpdatePeers(1);
	net::ConnectionEvent gone {};
	gone.state = net::ConnectionState::Disconnected;
	gone.peer = PeerId;
	bag.container = C::Cursor;
	StackGuest(Guest, 1, 2, cell);
	OnConnection(nullptr, &gone, nullptr);
	refused("disconnect invalidates the view", 2, cell);
	const uint8_t reopened[] = {aff::MapsPage, 0, 0};
	OnHostMessage(nullptr, g_channel, PeerId, MessageTabOpen, reopened, sizeof(reopened), nullptr);
	refused("reused peer waits for its own watch", 2, cell);
	UpdatePeers(1);
	Check(stored == 200 && incoming == 50, "same peer number and item IDs cannot replay a pre-disconnect drop");
	State(0, 0);
	bag.container = C::SharedStash;
	bag.sharedStashPage = 3;
	UpdatePeers(1);
	Check(!feedback && bag.sharedStashPage == 3, "reused handle discards the previous backpack snapshot");
	OnHostMessage(nullptr, g_channel, PeerId, MessageTabOpen, reopened, sizeof(reopened), nullptr);
	home.code = aff::Code("m41");  // no current affinity home
	home.quantity = 1;  // misleading SDK count
	for (int32_t count : {255, 51, 50, 0}) {
		home.container = C::SharedStash;
		home.sharedStashPage = aff::MapsPage;
		stored = count;
		failQuantity = true;
		UpdatePeers(1);
		Check(home.container == C::SharedStash && stored == count, "unreadable homeless item stays put");
		failQuantity = false;
		UpdatePeers(1);
		UpdatePeers(1);
		Check(home.container == (count > aff::WithdrawMax ? C::SharedStash : C::Inventory) &&
		      stored == count && incoming == 50 && !wrong, "guest tidy conserves homeless items without exceeding 50");
	}
	// One press (Diablo #1705): the guest names nothing, the host finds the items. No tab has to be open.
	State(0, 0);
	const auto press = [] {
		feedback = 0;
		const uint32_t unused = 0;
		g_network->sendToHost(nullptr, g_channel, MessageDepositAll, &unused, sizeof(unused));
		Check(bag.container != C::SharedStash, "the press itself moves nothing");
		UpdatePeers(1);
	};
	for (auto code : {aff::Code("irra"), aff::Code("dcbl")}) {
		const auto cell = aff::HomeOf(code);
		Prepare(code, 0);
		bag.y = 6;
		press();
		Check(bag.container == C::SharedStash && bag.sharedStashPage == cell.page && bag.x == cell.column && bag.y == cell.row &&
		      feedback == code, "one press fills the empty cell, also from the charm rows");
		feedback = 0;
		UpdatePeers(1);
		Check(!feedback, "the watch does not route it twice");
		Prepare(code, 240);
		press();
		Check(stored == 255 && incoming == 35 && bag.container == C::Inventory && home.container == C::SharedStash &&
		      feedback == code, "one press tops up and leaves the rest");
		press();
		Check(stored == 255 && incoming == 35 && bag.container == C::Inventory && !feedback, "a full cell changes nothing");
		Prepare(code, 200);
		failBorrow = true;
		press();
		failBorrow = false;
		Check(stored == 250 && !incoming && home.container == C::SharedStash && feedback == code, "a full inventory still merges");
		Prepare(code, 200);
		bag.container = C::Cube;
		press();
		Check(stored == 200 && incoming == 50 && bag.container == C::Cube && !feedback, "a Cube outside the inventory keeps its items");
		cubeHeld = true;
		press();
		cubeHeld = false;
		Check(stored == 250 && !incoming && feedback == code, "a Cube in the inventory gives its items");
	}
	for (const char* name : {"uba", "rtmf"}) {
		Prepare(aff::Code(name), 0);
		press();
		Check(bag.container == C::Inventory && !feedback, "the Uber Ancients map and the legacy fragment stay");
	}
	// BRODIABLO/Diablo#1711: maps. Items are page[i]; a new one gets the next handle and runtime ID.
	bag = home = {};
	const auto add = [](const char* code, items::Quality quality, C container, uint32_t at = 0, int32_t x = 0, int32_t y = 0,
	                    int32_t count = 1) {
		const auto id = static_cast<uint32_t>(100 + page.size());
		page.push_back({.structSize = items::ItemInfoSize, .handle = id, .code = aff::Code(code), .runtimeId = id, .container = container,
		                .sharedStashPage = at, .x = x, .y = y, .quality = quality});
		if (quality == items::Quality::Normal) counts[id] = count;
		return page.size() - 1;
	};
	const auto stash = [&](const char* code, items::Quality quality, int32_t x, int32_t count = 1) {
		const auto at = aff::HomeOf(aff::Code(code));
		return add(code, quality, C::SharedStash, at.page, x, at.row, count);
	};
	const auto bagged = [](size_t i) { return page[i].code && page[i].container == C::Inventory; };
	const auto home_of = [](size_t i) {
		const auto at = aff::HomeOf(page[i].code);
		return page[i].container == C::SharedStash && page[i].sharedStashPage == at.page && page[i].y == at.row &&
		       (at.column < 0 || page[i].x == at.column);
	};
	const auto apart = [](size_t a, size_t b) { return page[a].x != page[b].x || page[a].y != page[b].y; };
	const auto reset = [] {
		page.clear();
		counts.clear();
		stuck = 0;
		moves = 0;
	};
	sameStats = true;
	using Q = items::Quality;
	reset();
	const size_t white = stash("m01", Q::Normal, 0, 5);
	const size_t w1 = add("m01", Q::Normal, C::Inventory), w2 = add("m01", Q::Normal, C::Inventory);
	const size_t b1 = add("m12", Q::Magic, C::Inventory), b2 = add("m12", Q::Magic, C::Inventory);
	const size_t unread = add("m05", Q::Rare, C::Inventory), uniq = add("m33", Q::Unique, C::Inventory);
	page[uniq].stateFlags = items::ItemStateIdentified;
	const size_t boss[] = {add("ubtm", Q::Normal, C::Inventory), add("dcma", Q::Normal, C::Inventory),
	                       add("rtma", Q::Normal, C::Inventory), add("luca", Q::Normal, C::Inventory)};
	const size_t cubeMap = add("m02", Q::Normal, C::Cube), cubeBoss = add("ubtm", Q::Normal, C::Cube);
	cubeHeld = true;
	g_network->sendToHost(nullptr, g_channel, MessageDepositAll, &quantityReads, sizeof(uint32_t));  // the press, repeated
	press();
	cubeHeld = false;
	Check(!page[w1].code && !page[w2].code && counts[page[white].handle] == 7 && home_of(white), "white maps join their stack");
	Check(home_of(b1) && home_of(b2) && apart(b1, b2), "two magic maps with equal stats stay two");
	Check(home_of(unread) && home_of(uniq), "unidentified and unique maps are deposited");
	Check(home_of(boss[0]) && home_of(boss[1]) && home_of(boss[2]) && home_of(boss[3]), "the four boss maps take their cells");
	Check(page[cubeMap].container == C::Cube && page[cubeBoss].container == C::Cube, "maps in the Cube stay");
	moves = 0;
	press();
	Check(!moves && !feedback && counts[page[white].handle] == 7, "another press moves nothing");
	const size_t second = add("dcma", Q::Normal, C::Inventory, 0, 3, 2);
	press();
	Check(bagged(second) && page[second].x == 3 && page[second].y == 2 && !moves && home_of(boss[1]),
	      "a second boss map stays on its cell, unmoved");

	reset();
	sameStats = false;
	stash("m01", Q::Normal, 0, 1);
	for (int i = 1; i < 100; ++i) add("m01", Q::Rare, C::SharedStash, aff::StoragePage(0), i % 10, i / 10);
	const size_t f1 = add("m01", Q::Rare, C::Inventory, 0, 4, 3), f2 = add("m03", Q::Normal, C::Inventory, 0, 5, 3);
	const size_t next = add("m05", Q::Magic, C::Inventory);
	failBorrow = true;  // and a full backpack
	press();
	failBorrow = false;
	Check(bagged(f1) && page[f1].x == 4 && page[f1].y == 3 && bagged(f2) && page[f2].x == 5 && counts[page[f2].handle] == 1,
	      "a full tier leaves its maps on their cells, also with a full backpack");
	Check(home_of(next), "a full tier does not stop the next map");

	reset();
	sameStats = true;
	const size_t kept = stash("m01", Q::Normal, 0, 49);
	const size_t j1 = add("m01", Q::Normal, C::Inventory), j2 = add("m01", Q::Normal, C::Inventory);
	failBorrow = true;
	press();
	failBorrow = false;
	Check(!page[j1].code && counts[page[kept].handle] == 50 && home_of(kept), "a white map joins its stack with a full backpack");
	Check(home_of(j2) && counts[page[j2].handle] == 1 && apart(kept, j2), "a full stack leaves the next map its own cell");

	reset();
	const size_t s1 = add("m01", Q::Rare, C::Inventory), s2 = add("m02", Q::Rare, C::Inventory, 0, 1, 0);
	const size_t s3 = add("m07", Q::Rare, C::Inventory, 0, 2, 0);
	stuck = page[s2].handle;
	press();
	Check(home_of(s1) && bagged(s2) && page[s2].x == 1 && home_of(s3), "a refused map stays and the rest are deposited");
	stuck = 0;
	press();
	Check(home_of(s1) && home_of(s2) && home_of(s3), "the next press takes it");
	// A boss entry item's difficulty tier (stat 370) is saved on the item, so it must go and stay whole: one to a cell,
	// never merged, edited, destroyed or made anew. A second of the same kind, maybe of another tier, stays.
	for (const char* code : {"ubtm", "dcma", "rtma", "luca"}) {
		reset();
		const size_t first = add(code, Q::Normal, C::Inventory), next_tier = add(code, Q::Normal, C::Inventory, 0, 1, 0);
		page[first].itemLevel = 1;  // tells the two apart
		page[next_tier].itemLevel = 2;
		writes = 0;
		press();
		press();
		Check(home_of(first) && bagged(next_tier) && page[next_tier].x == 1 && page[first].itemLevel == 1 &&
		          page[next_tier].itemLevel == 2 && page[first].runtimeId != page[next_tier].runtimeId && moves == 1 && !writes,
		      "two boss entry items of one kind never merge: one takes the cell, the other stays unmoved");
	}
	// BRODIABLO/Diablo#1739: a quick-move (Ctrl+click) into a full backpack still joins the stack. A guest's item is still
	// in the backpack (no free cell); D2R's own move leaves one, the cell the item came from. The personal stash holds the
	// stored stack; with that full too the item stays in the backpack, never in a second cell.
	bag = home = {};
	sameStats = true;
	g_connected = true;  // the disconnect above cleared it
	g_viewPage = aff::MapsPage;
	SendTabOpen(true);
	UpdatePeers(1);
	const auto click = [](size_t i) {
		feedback = 0;
		Check(SendGuestDeposit(page[i].runtimeId, page[i].code, page[i].x, page[i].y), "Ctrl request sent");
		UpdatePeers(1);
		UpdatePeers(1);
	};
	const auto moved = [](size_t i) {  // D2R's own quick-move: the watch sees the item gone from the backpack
		UpdatePeers(1);
		page[i].container = C::SharedStash;
		page[i].sharedStashPage = 3;
		feedback = 0;
		room = 1;
		UpdatePeers(1);
		UpdatePeers(1);
	};
	for (const char* code : {"m12", "irra", "dcbl"}) {
		for (const bool native : {false, true}) {
			for (const bool full : {false, true}) {
				reset();
				room = -1;
				const size_t stored_stack = stash(code, Q::Normal, aff::HomeOf(aff::Code(code)).column < 0 ? 0 : aff::HomeOf(aff::Code(code)).column, 5);
				const size_t in = add(code, Q::Normal, C::Inventory, 0, 4, 2);
				room = 0;
				fullPersonal = full;
				writes = 0;
				native ? moved(in) : click(in);
				if (full) {
					Check(bagged(in) && counts[page[in].handle] == 1 && home_of(stored_stack) && counts[page[stored_stack].handle] == 5 &&
					          !writes && !feedback, "a full backpack and personal stash: the item stays in the backpack, unmerged");
				} else {
					Check(!page[in].code && counts[page[stored_stack].handle] == 6 && home_of(stored_stack),
					      "a full backpack: the quick-moved item joins its stack");
				}
				fullPersonal = false;
			}
		}
		reset();
		const size_t stored_stack = stash(code, Q::Normal, aff::HomeOf(aff::Code(code)).column < 0 ? 0 : aff::HomeOf(aff::Code(code)).column, 5);
		const size_t in = add(code, Q::Normal, C::Inventory, 0, 4, 2);
		room = 0;
		failDestroy = true;
		click(in);
		failDestroy = false;
		// a map then takes its own cell, as after any failed merge; a material stays in the backpack
		Check(page[in].code && counts[page[in].handle] == 1 && home_of(stored_stack) && counts[page[stored_stack].handle] == 5,
		      "an interrupted merge with a full backpack keeps both counts");
	}
	reset();
	sameStats = false;
	const size_t other_stats = stash("m12", Q::Normal, 0, 5);
	const size_t differs = add("m12", Q::Normal, C::Inventory, 0, 4, 2);
	room = 0;
	click(differs);
	Check(home_of(differs) && apart(other_stats, differs) && counts[page[other_stats].handle] == 5 &&
	          counts[page[differs].handle] == 1, "maps with different stats never merge");
	sameStats = true;
	room = -1;
	SendTabOpen(false);
	g_viewPage = 0;
	State(0, 0);
	UpdatePeers(1);
	reset();
	sameStats = false;
	bag = home = {};
	Prepare(aff::Code("irra"), 0);
	bag.container = C::Cursor;
	press();
	Check(bag.container == C::Cursor && !feedback, "an item on the cursor stops the press");
	// A withdrawn stack above 50 whose cell refuses it is moved in the inventory again: that sends the client the count
	Prepare(aff::Code("irra"), 80, true);
	bag.code = aff::Code("dcbl");  // the busy cursor: the whole stack goes home
	bag.container = C::Cursor;
	home.container = C::Inventory;
	moves = 0;
	ResetPass();
	g_handTaken = home.runtimeId;  // the hand path: no createItem here
	Withdraw(Guest, {home.runtimeId, home.code, home.handle});
	Check(moves == 2 && home.container == C::Inventory && stored == 80, "a refused withdrawal above 50 is published again");
	failReturn = false;
	Check(!wrong, "only the sender's items were touched");
	OnHostMessage(nullptr, g_channel, PeerId, MessageTabOpen, reopened, sizeof(reopened), nullptr);
    // The host has a different base open. Tidy must not try to move
    // or merge two maps already visible in the guest's selected base.
    g_shown = aff::BaseCode(0, 0);
    const uint32_t guestBase = aff::BaseCode(1, 1);
    bag = {.handle = 1, .code = guestBase, .runtimeId = 1, .container = C::SharedStash,
           .sharedStashPage = aff::MapsPage, .x = 2, .y = 2, .quality = items::Quality::Normal};
    home = bag;
    home.handle = home.runtimeId = 2;
    home.x = 3;
    incoming = stored = aff::WithdrawMax;
    g_pass.gone.count = 0;
    ResetPass();
    Each(nullptr, Guest, &StashOnly, ReadStash, &g_pass);
    quantityReads = 0;
    Tidy(Guest, guestBase, true);
    Check(g_pass.reservedCount == 2 && quantityReads == 0, "guest tidy leaves the guest's selected base alone");

	// BRODIABLO/Diablo#1709: the HD Maps tab shows a tier's whole storage page, so looking at it moves nothing, also where the
	// maps of one base run past its own row. `base` is 0 in HD, the shown base in Legacy.
	bag = home = {};
	const uint32_t rare = aff::Code("m12");
	// `view` copies also fill the first cells of the Maps page's map view
	const auto lay = [&](int count, uint32_t at, int32_t firstRow, int view) {
		page.clear();
		for (int i = 0; i < count; ++i) {
			const auto id = static_cast<uint32_t>(100 + i);
			page.push_back({.structSize = items::ItemInfoSize, .handle = id, .code = rare, .runtimeId = id, .container = C::SharedStash,
			                .sharedStashPage = at, .x = i % 10, .y = (firstRow + i / 10) % 10, .quality = items::Quality::Rare});
		}
		for (int i = 0; i < view; ++i) {
			const auto id = static_cast<uint32_t>(300 + i);
			const aff::Cell cell = aff::MapView(i);
			page.push_back({.structSize = items::ItemInfoSize, .handle = id, .code = rare, .runtimeId = id, .container = C::SharedStash,
			                .sharedStashPage = aff::MapsPage, .x = cell.x, .y = cell.y, .quality = items::Quality::Rare});
		}
		g_pass.gone.count = 0;
		ResetPass();
		Each(nullptr, Guest, &StashOnly, ReadStash, &g_pass);
		moves = 0;
	};
	const auto still = [&](int count, uint32_t at, int32_t firstRow, uint32_t base, bool guest, const char* name, int view = 0) {
		lay(count, at, firstRow, view);
		Tidy(Guest, base, guest);
		Check(static_cast<int>(g_pass.reservedCount) == count + view && moves == 0, name);
	};
	const auto row = aff::HomeOf(rare);
	still(12, row.page, row.row, 0, true, "guest tidy leaves 12 rare maps of one base where they are");
	still(100, row.page, 0, 0, true, "guest tidy leaves a full storage page where it is");
	still(12, row.page, row.row, 0, false, "host tidy leaves 12 rare maps of one base where they are");
	still(4, aff::MapsPage, 2, 0, true, "guest tidy leaves maps on the Maps page's map cells in HD");
	still(12, row.page, row.row, aff::Code("m02"), true, "Legacy guest tidy leaves maps past their row");
	still(100, row.page, 0, rare, true, "Legacy guest tidy leaves a full page of the shown base", aff::MapViewCells);
	still(100, row.page, 0, rare, false, "Legacy host tidy leaves a full page of the shown base", aff::MapViewCells);
	// Legacy shows only the Maps page's map cells: a map stored past its base's row refills a free one
	for (const bool guest : {false, true}) {
		lay(12, row.page, (row.row + 1) % 10, aff::MapViewCells - 1);
		Tidy(Guest, rare, guest);
		int shown = 0;
		for (const auto& item : page) shown += item.sharedStashPage == aff::MapsPage && aff::InMapView(item.x, item.y);
		Check(moves == 1 && shown == aff::MapViewCells, "Legacy tidy brings one map past its row into a free view cell");
	}
	// Off its place still goes home: another tier's page, and in Legacy another base's map on the Maps page
	const auto routed = [&](uint32_t at, int32_t y, uint32_t base, bool guest, const char* name) {
		page.assign(1, {.structSize = items::ItemInfoSize, .handle = 100, .code = rare, .runtimeId = 100, .container = C::SharedStash,
		                .sharedStashPage = at, .x = 4, .y = y, .quality = items::Quality::Rare});
		g_pass.gone.count = 0;
		ResetPass();
		Each(nullptr, Guest, &StashOnly, ReadStash, &g_pass);
		Tidy(Guest, base, guest);
		Check(page[0].container == C::SharedStash && page[0].sharedStashPage == row.page && page[0].y == row.row, name);
	};
	for (const bool guest : {false, true}) {
		routed(aff::StoragePage(0), 5, 0, guest, "tidy sends a map on another tier's page home");
		routed(aff::MapsPage, 0, 0, guest, "tidy sends a map under the tab's buttons home");
		routed(aff::MapsPage, 2, aff::Code("m02"), guest, "Legacy tidy sends another base's map off the Maps page");
	}
	Check(!wrong, "tidy acts for its own player only");
	// #3728: twenty guests join and leave without a Disconnected event; the first guest stays.
	static net::PeerHandle here;
	NetworkService directory {};
	directory.sendToClient = [](const PluginContext*, net::ChannelHandle, net::PeerHandle peer, uint16_t, const void*, uint32_t) noexcept {
		return peer == PeerId || peer == here ? net::Result::Success : net::Result::StaleHandle;
	};
	const auto* const before = std::exchange(g_network, &directory);
	const auto listed = [](net::PeerHandle peer) {
		return std::any_of(std::begin(g_peers), std::end(g_peers), [peer](const Peer& p) { return p.handle == peer && p.open; });
	};
	OnHostMessage(nullptr, g_channel, PeerId, MessageTabOpen, reopened, sizeof(reopened), nullptr);
	bool all = true;
	for (net::PeerHandle peer = 100; peer < 120; ++peer) {
		here = peer;
		OnHostMessage(nullptr, g_channel, peer, MessageTabOpen, reopened, sizeof(reopened), nullptr);
		all = all && listed(peer);
	}
	Check(all, "each new guest's open tab reaches the watch");
	Check(listed(PeerId), "the guest that stays keeps its slot");
	g_network = before;
	return failures ? 1 : 0;
}
