// A guest's inventory, native quick move and shared pages behind the real watch, Route and Merge (#2191).
#include "../core-ui/stash_affinity_parts/cells.cpp"
#include "../core-ui/stash_affinity_parts/stacking.cpp"
#include "../core-ui/stash_affinity_parts/routing.cpp"
#include "../core-ui/stash_affinity_parts/watch.cpp"
#include "../core-ui/stash_affinity_parts/deposit_all.cpp"

#include <vector>

namespace stash_tabs {
auto HasPage(uint32_t) noexcept -> bool { return true; }
}

#include "../core-ui/stash_affinity_parts/withdrawal.cpp"

namespace {
using namespace stash_affinity;
using namespace D2RL;
using Result = Items::Result;
constexpr PlayerHandle Guest = 21;
constexpr net::PeerHandle PeerId = 11;
items::ItemInfo bag, home;
std::vector<items::ItemInfo> page;  // a storage page's maps, handles from 100
int moves;
int32_t incoming, stored;
bool failReturn, wrong, failDestroy, failBorrow, failRead, failRest, retryReturn, failUndo, failQuantity;
bool inCommand, unavailable;
bool cubeHeld;  // the Horadric Cube is in the inventory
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
	const auto& to = op.move.destination;
	if (failBorrow && to.container == C::Inventory) return Result::Conflict;
	if (op.item == 2 && to.container == C::SharedStash && (failReturn || std::exchange(retryReturn, false))) return Result::Conflict;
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
auto GuestRowAllowed(D2RL::PlayerHandle player, int32_t row) noexcept -> bool {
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
		*value = unit == 1 ? incoming : stored;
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
	g_inventory = &inventory;
	ItemService service {};
	service.executeExistingItemTransaction = Transfer;
	service.getItemInfo = [](const PluginContext*, ItemHandle id, items::ItemInfo* info) noexcept {
		*info = id >= 100 ? page[id - 100] : id == 1 ? bag : home;
		return info->code ? Result::Success : Result::Conflict;
	};
	service.editNativeItem = [](const PluginContext*, ItemHandle, items::NativeItemEditCallback, void*) noexcept {
		return Result::Conflict;  // the map stats: not read here
	};
	service.editItem = [](const PluginContext*, PlayerHandle p, ItemHandle id, const items::ItemEdit* edit) noexcept {
		wrong |= p != Guest;
		if (capped && edit->quantity > 50) return Result::Unsupported;
		if (id == 2 && edit->quantity == 200 && std::exchange(failUndo, false)) return Result::Conflict;
		if (failRest && id == 1 && edit->quantity == 35) return Result::Conflict;
		if (id == 1 && edit->quantity == static_cast<uint32_t>(incoming)) refreshed = bag.runtimeId;
		(id == 1 ? incoming : stored) = static_cast<int32_t>(edit->quantity);
		return Result::Success;
	};
	service.destroyItem = [](const PluginContext*, PlayerHandle p, ItemHandle id, items::SocketedItemPolicy) noexcept {
		wrong |= p != Guest || id != 1;
		if (failDestroy) return Result::Conflict;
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
		*player = peer == PeerId ? resolvedGuest : peer + 10;
		return net::Result::Success;
	};
	network.sendToClient = [](const PluginContext*, net::ChannelHandle, net::PeerHandle peer, uint16_t id,
	                          const void* data, uint32_t size) noexcept {
		wrong |= peer != PeerId || id != MessageGlow || size != sizeof(feedback);
		std::memcpy(&feedback, data, sizeof(feedback));
		return net::Result::Success;
	};
	g_network = &network;
	ThreadService threads {};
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
	for (const char* name : {"m01", "ubtm", "luca", "rtmf"}) {
		Prepare(aff::Code(name), 0);
		press();
		Check(bag.container == C::Inventory && !feedback, "maps and the legacy fragment stay");
	}
	Prepare(aff::Code("irra"), 0);
	bag.container = C::Cursor;
	press();
	Check(bag.container == C::Cursor && !feedback, "an item on the cursor stops the press");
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
    return failures ? 1 : 0;
}
